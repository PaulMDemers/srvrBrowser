#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "wire.h"
#include "request_end.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int read_all(void *buffer, size_t length) {
    unsigned char *p = buffer;
    while (length) {
        ssize_t n = read(WIRE_FD, p, length);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        p += (size_t)n;
        length -= (size_t)n;
    }
    return 0;
}
static int write_all(const void *buffer, size_t length) {
    const unsigned char *p = buffer;
    while (length) {
        ssize_t n = write(WIRE_FD, p, length);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        p += (size_t)n;
        length -= (size_t)n;
    }
    return 0;
}
int main(void) {
    signal(SIGPIPE, SIG_IGN);
    unsigned char bytes[WIRE_HEADER];
    wire_header request;
    if (read_all(bytes, sizeof bytes) || !wire_decode(bytes, &request) ||
        !wire_request_valid(&request) || request.length > 128) return 2;
    char mode[129];
    if (read_all(mode, request.length)) return 2;
    /* Match the renderer's request boundary. Otherwise a fast helper can
     * exit before the host half-closes and turn a valid reply into ENOTCONN. */
    if (!request_ended(WIRE_FD)) return 2;
    mode[request.length] = 0;
    if (!strcmp(mode, "exit")) return 7;
    if (!strncmp(mode, "fd:", 3)) {
        char *end;
        long descriptor = strtol(mode + 3, &end, 10);
        if (*end || descriptor < 4 || descriptor > 100000) return 2;
        errno = 0;
        if (fcntl((int)descriptor, F_GETFD) != -1 || errno != EBADF) return 9;
    }
    if (!strcmp(mode, "timeout")) {
        struct timespec pause = {5, 0};
        while (nanosleep(&pause, &pause) && errno == EINTR) { }
        return 0;
    }
    wire_header reply = {.kind = WIRE_FRAME, .id = request.id, .width = request.width,
                         .height = request.height, .scroll = request.scroll,
                         .length = request.width * request.height * 4, .document_height = 900};
    if (!strcmp(mode, "reject")) {
        reply.kind = WIRE_REJECT; reply.length = 0; reply.document_height = 0;
    } else if (!strcmp(mode, "stale")) ++reply.id;
    else if (!strcmp(mode, "oversize")) reply.length += 4;
    wire_encode(bytes, &reply);
    if (!strcmp(mode, "truncated-header")) return write_all(bytes, 7) ? 2 : 0;
    if (write_all(bytes, sizeof bytes)) return 2;
    if (!strcmp(mode, "reject") || !strcmp(mode, "stale") || !strcmp(mode, "oversize")) return 0;
    if (!strcmp(mode, "truncated-body")) return write_all("\0", 1) ? 2 : 0;
    unsigned char zero[4096] = {0};
    size_t remaining = reply.length;
    if (!strcmp(mode, "bad-pixel")) {
        const unsigned char invalid[] = {255, 0, 0, 0};
        if (write_all(invalid, sizeof invalid)) return 2;
        remaining -= sizeof invalid;
    }
    while (remaining) {
        size_t n = remaining < sizeof zero ? remaining : sizeof zero;
        if (write_all(zero, n)) return 2;
        remaining -= n;
    }
    if (!strcmp(mode, "trailing") && write_all("x", 1)) return 2;
    if (!strcmp(mode, "close-hang")) {
        close(WIRE_FD);
        struct timespec pause = {5, 0};
        while (nanosleep(&pause, &pause) && errno == EINTR) { }
    }
    if (!strcmp(mode, "nonzero")) return 8;
    return 0;
}
