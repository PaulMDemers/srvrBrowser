#define _DARWIN_C_SOURCE
#include "process.h"
#include "wire.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int now_ms(uint64_t *out) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) || now.tv_sec < 0 ||
        (uint64_t)now.tv_sec > (UINT64_MAX - 999) / 1000) return -1;
    *out = (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
    return 0;
}

static int before_deadline(uint64_t deadline) {
    uint64_t now;
    if (now_ms(&now)) return RENDER_FAILED;
    return now < deadline ? RENDER_OK : RENDER_TIMEOUT;
}

/* The borrowed descriptor is observed, never read or closed. */
static int cancellation(int fd, uint64_t deadline) {
    for (;;) {
        int status = before_deadline(deadline);
        if (status != RENDER_OK || fd < 0) return status;
        struct pollfd event = {.fd = fd, .events = POLLIN};
        int result = poll(&event, 1, 0);
        if (result < 0 && errno == EINTR) continue;
        if (result < 0) return RENDER_FAILED;
        if (event.revents & POLLNVAL) return RENDER_INVALID;
        if (event.revents & (POLLIN | POLLHUP)) return RENDER_CANCELLED;
        if (event.revents & POLLERR) return RENDER_FAILED;
        return RENDER_OK;
    }
}

/* The caller owns this child's wait status and must not concurrently reap it
 * or change SIGCHLD disposition while render_run is active. Auto-reaping
 * removes the ownership guarantee needed before signaling a child. */
static int child_reaping_owned(void) {
    struct sigaction action;
    return !sigaction(SIGCHLD, NULL, &action) && action.sa_handler != SIG_IGN &&
           !(action.sa_flags & SA_NOCLDWAIT);
}

static int ready(int fd, short events, uint64_t deadline, int cancel_fd) {
    for (;;) {
        int status = cancellation(cancel_fd, deadline);
        if (status != RENDER_OK) return status;
        uint64_t now;
        if (now_ms(&now)) return RENDER_FAILED;
        if (now >= deadline) return RENDER_TIMEOUT;
        uint64_t left = deadline - now;
        int timeout = left > INT_MAX ? INT_MAX : (int)left;
        struct pollfd descriptors[2] = {{.fd = fd, .events = events},
                                        {.fd = cancel_fd, .events = POLLIN}};
        int result = poll(descriptors, cancel_fd >= 0 ? 2 : 1, timeout);
        if (result < 0 && errno == EINTR) continue;
        if (result < 0) return RENDER_FAILED;
        if (!result) continue;
        if (cancel_fd >= 0) {
            if (descriptors[1].revents & POLLNVAL) return RENDER_INVALID;
            if (descriptors[1].revents & (POLLIN | POLLHUP)) return RENDER_CANCELLED;
            if (descriptors[1].revents & POLLERR) return RENDER_FAILED;
        }
        if (descriptors[0].revents & POLLNVAL) return RENDER_FAILED;
        if (descriptors[0].revents & (events | POLLHUP | POLLERR)) return RENDER_OK;
    }
}

static int transfer(int fd, void *buffer, size_t length, int writing, uint64_t deadline,
                    int cancel_fd) {
    unsigned char *p = buffer;
    while (length) {
        int status = cancellation(cancel_fd, deadline);
        if (status != RENDER_OK) return status;
        ssize_t n = writing ? write(fd, p, length) : read(fd, p, length);
        if (n > 0) { p += (size_t)n; length -= (size_t)n; continue; }
        if (!n) return RENDER_FAILED;
        if (errno == EINTR) continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK) return RENDER_FAILED;
        int result = ready(fd, writing ? POLLOUT : POLLIN, deadline, cancel_fd);
        if (result != RENDER_OK) return result;
    }
    return RENDER_OK;
}

static int expect_eof(int fd, uint64_t deadline, int cancel_fd) {
    unsigned char extra;
    for (;;) {
        int status = cancellation(cancel_fd, deadline);
        if (status != RENDER_OK) return status;
        ssize_t n = read(fd, &extra, 1);
        if (!n) return RENDER_OK;
        if (n > 0) return RENDER_FAILED;
        if (errno == EINTR) continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK) return RENDER_FAILED;
        int result = ready(fd, POLLIN, deadline, cancel_fd);
        if (result != RENDER_OK) return result;
    }
}

/* Descriptor duplication keeps the protocol fd distinct from both socket
 * ends and stdio, regardless of which descriptors were initially open. */
static int move_socket(int fd) {
    int moved = fcntl(fd, F_DUPFD_CLOEXEC, WIRE_FD + 1);
    close(fd);
    return moved;
}

static int spawn_child(const char *executable, int endpoint, pid_t *pid) {
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attrs;
    if (posix_spawn_file_actions_init(&actions)) return -1;
    if (posix_spawnattr_init(&attrs)) {
        posix_spawn_file_actions_destroy(&actions);
        return -1;
    }
    int error = posix_spawnattr_setflags(&attrs, POSIX_SPAWN_CLOEXEC_DEFAULT);
    if (!error) error = posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0);
    if (!error) error = posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
    if (!error) error = posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
    if (!error) error = posix_spawn_file_actions_adddup2(&actions, endpoint, WIRE_FD);
    if (!error) error = posix_spawn_file_actions_addclose(&actions, endpoint);
    char *const args[] = {(char *)executable, NULL};
    char *const environment[] = {NULL};
    pid_t spawned = -1;
    if (!error) error = posix_spawn(&spawned, executable, &actions, &attrs, args, environment);
    posix_spawnattr_destroy(&attrs);
    posix_spawn_file_actions_destroy(&actions);
    if (!error) *pid = spawned;
    return error ? -1 : 0;
}

static uint64_t microseconds(struct timeval value) {
    if (value.tv_sec < 0 || value.tv_usec < 0) return 0;
    uint64_t seconds = (uint64_t)value.tv_sec, usec = (uint64_t)value.tv_usec;
    if (seconds > UINT64_MAX / 1000000) return UINT64_MAX;
    uint64_t whole = seconds * 1000000;
    return usec > UINT64_MAX - whole ? UINT64_MAX : whole + usec;
}

static void record_usage(render_usage *usage, const struct rusage *child) {
    if (!usage) return;
    usage->reaped = 1;
    usage->user_us = microseconds(child->ru_utime);
    usage->system_us = microseconds(child->ru_stime);
    usage->peak_bytes = child->ru_maxrss > 0 ? (uint64_t)child->ru_maxrss : 0;
}

static int child_exit(pid_t pid, uint64_t deadline, int cancel_fd, int *reaped,
                      render_usage *usage) {
    for (;;) {
        int check = cancellation(cancel_fd, deadline);
        if (check != RENDER_OK) return check;
        uint64_t now;
        if (now_ms(&now)) return RENDER_FAILED;
        if (now >= deadline) return RENDER_TIMEOUT;
        int status;
        struct rusage child;
        pid_t result = wait4(pid, &status, WNOHANG, &child);
        if (result == pid) {
            *reaped = 1;
            record_usage(usage, &child);
            int time_status = cancellation(cancel_fd, deadline);
            if (time_status != RENDER_OK) return time_status;
            return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? RENDER_OK : RENDER_FAILED;
        }
        if (result < 0 && errno == EINTR) continue;
        if (result < 0) {
            if (errno == ECHILD) *reaped = 1;
            return RENDER_FAILED;
        }
        uint64_t left = deadline - now;
        int pause = left < 10 ? (int)left : 10;
        struct pollfd event = {.fd = cancel_fd, .events = POLLIN};
        int polled = poll(cancel_fd >= 0 ? &event : NULL, cancel_fd >= 0 ? 1 : 0, pause);
        if (polled < 0 && errno != EINTR) return RENDER_FAILED;
        if (polled > 0) {
            if (event.revents & POLLNVAL) return RENDER_INVALID;
            if (event.revents & (POLLIN | POLLHUP)) return RENDER_CANCELLED;
            if (event.revents & POLLERR) return RENDER_FAILED;
        }
    }
}

static void stop_child(pid_t pid, render_usage *usage) {
    if (pid <= 0 || !child_reaping_owned()) return;
    pid_t state;
    struct rusage child;
    do state = wait4(pid, NULL, WNOHANG, &child); while (state < 0 && errno == EINTR);
    if (state == pid) {
        record_usage(usage, &child);
        return;
    }
    if (state != 0) return; /* Auto-reaped or no longer our child. */
    (void)kill(pid, SIGKILL);
    do state = wait4(pid, NULL, 0, &child); while (state < 0 && errno == EINTR);
    if (state == pid) record_usage(usage, &child);
}

int render_run_measured(const char *executable, const void *html, size_t length, uint32_t id,
                        uint32_t width, uint32_t height, uint32_t scroll, int timeout_ms,
                        int cancel_fd, render_frame *frame, render_usage *usage) {
    if (usage) *usage = (render_usage){0};
    if (!executable || executable[0] != '/' || !html || !frame || timeout_ms <= 0 ||
        length > WIRE_MAX_INPUT || cancel_fd < -1) return RENDER_INVALID;
    if (cancel_fd >= 0) {
        int flags;
        do flags = fcntl(cancel_fd, F_GETFL); while (flags < 0 && errno == EINTR);
        if (flags < 0 || (flags & O_ACCMODE) == O_WRONLY) return RENDER_INVALID;
    }
    wire_header request = {.kind = WIRE_RENDER, .id = id, .width = width, .height = height,
                           .scroll = scroll, .length = (uint32_t)length};
    if (!wire_request_valid(&request)) return RENDER_INVALID;
    if (!child_reaping_owned()) return RENDER_FAILED;
    uint64_t start;
    if (now_ms(&start) || start > UINT64_MAX - (uint64_t)timeout_ms) return RENDER_FAILED;
    uint64_t deadline = start + (uint64_t)timeout_ms;
    int early = cancellation(cancel_fd, deadline);
    if (early != RENDER_OK) return early;
    int sockets[2] = {-1, -1}, result = RENDER_FAILED, reaped = 0;
    pid_t pid = -1;
    uint32_t *pixels = NULL;
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets)) return RENDER_FAILED;
    sockets[0] = move_socket(sockets[0]);
    if (sockets[0] < 0) goto done;
    sockets[1] = move_socket(sockets[1]);
    if (sockets[1] < 0) goto done;
    int one = 1;
    if (setsockopt(sockets[0], SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one))) goto done;
    int flags = fcntl(sockets[0], F_GETFL);
    if (flags < 0 || fcntl(sockets[0], F_SETFL, flags | O_NONBLOCK) < 0) goto done;
    result = cancellation(cancel_fd, deadline);
    if (result != RENDER_OK) goto done;
    if (spawn_child(executable, sockets[1], &pid)) { result = RENDER_FAILED; goto done; }
    if (usage) usage->spawned = 1;
    close(sockets[1]); sockets[1] = -1;
    unsigned char header[WIRE_HEADER];
    wire_encode(header, &request);
    result = transfer(sockets[0], header, sizeof(header), 1, deadline, cancel_fd);
    if (result != RENDER_OK) goto done;
    result = transfer(sockets[0], (void *)html, length, 1, deadline, cancel_fd);
    if (result != RENDER_OK) goto done;
    for (;;) {
        result = cancellation(cancel_fd, deadline);
        if (result != RENDER_OK) goto done;
        if (!shutdown(sockets[0], SHUT_WR)) break;
        if (errno != EINTR) { result = RENDER_FAILED; goto done; }
    }
    result = transfer(sockets[0], header, sizeof(header), 0, deadline, cancel_fd);
    if (result != RENDER_OK) goto done;
    wire_header reply;
    if (!wire_decode(header, &reply) || !wire_reply_valid(&reply, &request)) {
        result = RENDER_FAILED;
        goto done;
    }
    if (reply.kind == WIRE_FRAME) {
        pixels = malloc(reply.length);
        if (!pixels) { result = RENDER_FAILED; goto done; }
        result = transfer(sockets[0], pixels, reply.length, 0, deadline, cancel_fd);
        if (result != RENDER_OK) goto done;
        if (!wire_unpack_pixels(pixels, width * height)) { result = RENDER_FAILED; goto done; }
        result = cancellation(cancel_fd, deadline);
        if (result != RENDER_OK) goto done;
    }
    result = expect_eof(sockets[0], deadline, cancel_fd);
    if (result != RENDER_OK) goto done;
    result = child_exit(pid, deadline, cancel_fd, &reaped, usage);
    if (result != RENDER_OK) goto done;
    result = cancellation(cancel_fd, deadline);
    if (result != RENDER_OK) goto done;
    if (reply.kind == WIRE_REJECT) { result = RENDER_REJECTED; goto done; }
    render_frame next = {.id = reply.id, .width = reply.width, .height = reply.height,
                         .scroll = reply.scroll, .document_height = reply.document_height,
                         .pixels = pixels};
    pixels = NULL;
    render_frame_dispose(frame);
    *frame = next;
    result = RENDER_OK;
done:
    if (sockets[0] >= 0) close(sockets[0]);
    if (sockets[1] >= 0) close(sockets[1]);
    if (pid > 0 && !reaped) stop_child(pid, usage);
    free(pixels);
    return result;
}

int render_run_cancelable(const char *executable, const void *html, size_t length, uint32_t id,
                          uint32_t width, uint32_t height, uint32_t scroll, int timeout_ms,
                          int cancel_fd, render_frame *frame) {
    return render_run_measured(executable, html, length, id, width, height, scroll,
                               timeout_ms, cancel_fd, frame, NULL);
}

int render_run(const char *executable, const void *html, size_t length, uint32_t id,
               uint32_t width, uint32_t height, uint32_t scroll, int timeout_ms,
               render_frame *frame) {
    return render_run_cancelable(executable, html, length, id, width, height, scroll,
                                 timeout_ms, -1, frame);
}
