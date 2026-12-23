#define _POSIX_C_SOURCE 200809L
#include "queue.h"
#ifdef SB_RENDER_XPC
#include "xpc/run.h"
#endif
#include "input.h"
#include "wire.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    unsigned char *html;
    char *path;
    size_t length;
    uint32_t id, width, height, scroll;
} job;

struct render_queue {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    pthread_t worker;
    int cancel_pipe[2], timeout;
    char *executable;
    void (*wake)(void *);
    void *context;
    job pending;
    bool active, superseded, stopping, available;
    uint32_t result_id;
    int result_status;
    render_frame result;
    render_source result_source;
    render_usage usage;
};

static int configure_fd(int fd) {
    int descriptor = fcntl(fd, F_GETFD);
    int status = fcntl(fd, F_GETFL);
    if (descriptor < 0 || status < 0 || fcntl(fd, F_SETFD, descriptor | FD_CLOEXEC) < 0 ||
        fcntl(fd, F_SETFL, status | O_NONBLOCK) < 0) return -1;
    return 0;
}

/* Called with the lock held. A full pipe already contains a wake signal. */
static bool signal_cancel(render_queue *queue) {
    unsigned char byte = 1;
    ssize_t n;
    do n = write(queue->cancel_pipe[1], &byte, 1); while (n < 0 && errno == EINTR);
    return n == 1 || (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK));
}

/* Submissions cannot signal while the worker drains and starts a job. */
static bool drain_cancel(render_queue *queue) {
    unsigned char bytes[256];
    for (;;) {
        ssize_t n = read(queue->cancel_pipe[0], bytes, sizeof(bytes));
        if (n > 0) continue;
        if (n < 0 && errno == EINTR) continue;
        return n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK);
    }
}

static void clear_result(render_queue *queue) {
    render_frame_dispose(&queue->result);
    free(queue->result_source.bytes);
    queue->result_source = (render_source){0};
    queue->available = false;
}

static void clear_job(job *item) {
    free(item->html);
    free(item->path);
    *item = (job){0};
}

static void *run_worker(void *context) {
    render_queue *queue = context;
    for (;;) {
        pthread_mutex_lock(&queue->lock);
        while (!queue->stopping && !queue->pending.html && !queue->pending.path)
            pthread_cond_wait(&queue->changed, &queue->lock);
        if (queue->stopping) {
            pthread_mutex_unlock(&queue->lock);
            return NULL;
        }
        job current = queue->pending;
        queue->pending = (job){0};
        bool ready = drain_cancel(queue);
        queue->active = true;
        queue->superseded = false;
        pthread_mutex_unlock(&queue->lock);

        render_frame frame = {0};
        render_usage usage = {0};
        bool file_job = current.path != NULL;
        int status = RENDER_FAILED;
        if (ready) {
            if (file_job) current.html = render_load_file(current.path, &current.length);
            if (file_job && !current.html) status = RENDER_FILE_ERROR;
#ifdef SB_RENDER_XPC
            /* The XPC host does not own a child or collect wait4 usage. */
            else status = render_xpc_run_cancelable(current.html, current.length, current.id,
                          current.width, current.height, current.scroll, queue->timeout,
                          queue->cancel_pipe[0], &frame);
#else
            else status = render_run_measured(queue->executable, current.html, current.length,
                          current.id, current.width, current.height, current.scroll, queue->timeout,
                          queue->cancel_pipe[0], &frame, &usage);
#endif
        }

        pthread_mutex_lock(&queue->lock);
        queue->active = false;
        /* Superseded results are discarded, but the work still counts. */
        queue->usage.spawned += usage.spawned;
        queue->usage.reaped += usage.reaped;
        queue->usage.user_us += usage.user_us;
        queue->usage.system_us += usage.system_us;
        if (usage.peak_bytes > queue->usage.peak_bytes) queue->usage.peak_bytes = usage.peak_bytes;
        bool publish = !queue->stopping && !queue->superseded;
        if (publish) {
            clear_result(queue);
            queue->result = frame;
            frame = (render_frame){0};
            queue->result_id = current.id;
            queue->result_status = status;
            if (file_job && status == RENDER_OK) {
                queue->result_source = (render_source){current.html, current.length};
                current.html = NULL;
            }
            queue->available = true;
        }
        pthread_mutex_unlock(&queue->lock);
        clear_job(&current);
        render_frame_dispose(&frame);
        if (publish && queue->wake) queue->wake(queue->context);
    }
}

render_queue *render_queue_create(const char *executable, int timeout_ms,
                                  void (*wake)(void *), void *context) {
    if (timeout_ms <= 0) return NULL;
#ifdef SB_RENDER_XPC
    if (executable) return NULL;
#else
    if (!executable || executable[0] != '/') return NULL;
#endif
    render_queue *queue = calloc(1, sizeof(*queue));
    if (!queue) return NULL;
    queue->cancel_pipe[0] = queue->cancel_pipe[1] = -1;
    queue->timeout = timeout_ms;
    queue->wake = wake;
    queue->context = context;
    if (executable) {
        queue->executable = strdup(executable);
        if (!queue->executable) { free(queue); return NULL; }
    }
    if (pthread_mutex_init(&queue->lock, NULL)) goto fail_path;
    if (pthread_cond_init(&queue->changed, NULL)) goto fail_mutex;
    if (pipe(queue->cancel_pipe)) goto fail_cond;
    if (configure_fd(queue->cancel_pipe[0]) || configure_fd(queue->cancel_pipe[1])) goto fail_pipe;
    if (pthread_create(&queue->worker, NULL, run_worker, queue)) goto fail_pipe;
    return queue;

fail_pipe:
    close(queue->cancel_pipe[0]);
    close(queue->cancel_pipe[1]);
fail_cond:
    pthread_cond_destroy(&queue->changed);
fail_mutex:
    pthread_mutex_destroy(&queue->lock);
fail_path:
    free(queue->executable);
    free(queue);
    return NULL;
}

/* Takes ownership of the candidate regardless of success. */
static int submit_job(render_queue *queue, job candidate) {
    pthread_mutex_lock(&queue->lock);
    if (queue->stopping || (queue->active && !signal_cancel(queue))) {
        pthread_mutex_unlock(&queue->lock);
        clear_job(&candidate);
        return RENDER_FAILED;
    }
    if (queue->active) queue->superseded = true;
    clear_job(&queue->pending);
    queue->pending = candidate;
    clear_result(queue);
    pthread_cond_signal(&queue->changed);
    pthread_mutex_unlock(&queue->lock);
    return RENDER_OK;
}

int render_queue_submit(render_queue *queue, const void *html, size_t length, uint32_t id,
                        uint32_t width, uint32_t height, uint32_t scroll) {
    if (!queue || !html || length > WIRE_MAX_INPUT) return RENDER_INVALID;
    wire_header request = {.kind = WIRE_RENDER, .id = id, .width = width, .height = height,
                           .scroll = scroll, .length = (uint32_t)length};
    if (!wire_request_valid(&request)) return RENDER_INVALID;
    unsigned char *copy = malloc(length);
    if (!copy) return RENDER_FAILED;
    memcpy(copy, html, length);
    return submit_job(queue, (job){.html = copy, .length = length, .id = id, .width = width,
                                   .height = height, .scroll = scroll});
}

int render_queue_submit_file(render_queue *queue, const char *path, uint32_t id,
                             uint32_t width, uint32_t height) {
    if (!queue || !path || path[0] != '/') return RENDER_INVALID;
    size_t length = strnlen(path, PATH_MAX);
    if (length == PATH_MAX) return RENDER_INVALID;
    wire_header request = {.kind = WIRE_RENDER, .id = id, .width = width, .height = height,
                           .length = 1};
    if (!wire_request_valid(&request)) return RENDER_INVALID;
    char *copy = malloc(length + 1);
    if (!copy) return RENDER_FAILED;
    memcpy(copy, path, length + 1);
    return submit_job(queue, (job){.path = copy, .id = id, .width = width, .height = height});
}

void render_queue_cancel(render_queue *queue) {
    if (!queue) return;
    pthread_mutex_lock(&queue->lock);
    if (queue->active) {
        queue->superseded = true;
        (void)signal_cancel(queue);
    }
    clear_job(&queue->pending);
    clear_result(queue);
    pthread_mutex_unlock(&queue->lock);
}

bool render_queue_take_source(render_queue *queue, uint32_t *id, int *status,
                              render_frame *frame, render_source *source) {
    if (!queue || !id || !status || !frame || (source && (source->bytes || source->length)))
        return false;
    pthread_mutex_lock(&queue->lock);
    if (!queue->available) {
        pthread_mutex_unlock(&queue->lock);
        return false;
    }
    *id = queue->result_id;
    *status = queue->result_status;
    if (*status == RENDER_OK) {
        render_frame_dispose(frame);
        *frame = queue->result;
        queue->result = (render_frame){0};
        if (source) {
            *source = queue->result_source;
            queue->result_source = (render_source){0};
        }
    }
    clear_result(queue);
    pthread_mutex_unlock(&queue->lock);
    return true;
}

bool render_queue_take(render_queue *queue, uint32_t *id, int *status, render_frame *frame) {
    return render_queue_take_source(queue, id, status, frame, NULL);
}

render_usage render_queue_usage(render_queue *queue) {
    if (!queue) return (render_usage){0};
    pthread_mutex_lock(&queue->lock);
    render_usage usage = queue->usage;
    pthread_mutex_unlock(&queue->lock);
    return usage;
}

render_usage render_queue_destroy(render_queue *queue) {
    if (!queue) return (render_usage){0};
    pthread_mutex_lock(&queue->lock);
    queue->stopping = true;
    if (queue->active) (void)signal_cancel(queue);
    clear_job(&queue->pending);
    clear_result(queue);
    pthread_cond_signal(&queue->changed);
    pthread_mutex_unlock(&queue->lock);
    pthread_join(queue->worker, NULL);
    close(queue->cancel_pipe[0]);
    close(queue->cancel_pipe[1]);
    pthread_cond_destroy(&queue->changed);
    pthread_mutex_destroy(&queue->lock);
    render_usage usage = queue->usage;
    free(queue->executable);
    free(queue);
    return usage;
}
