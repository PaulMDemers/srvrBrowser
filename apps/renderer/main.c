#include "paint.h"
#include "request_end.h"
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

static int read_exact(int fd, void *buffer, size_t length) {
    unsigned char *p = buffer;
    while (length) {
        ssize_t count = read(fd, p, length);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return -1;
        p += (size_t)count;
        length -= (size_t)count;
    }
    return 0;
}

static int write_exact(int fd, const void *buffer, size_t length) {
    const unsigned char *p = buffer;
    while (length) {
        ssize_t count = write(fd, p, length);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return -1;
        p += (size_t)count;
        length -= (size_t)count;
    }
    return 0;
}

static int discard_exact(int fd, size_t length) {
    unsigned char buffer[4096];
    while (length) {
        size_t chunk = length < sizeof buffer ? length : sizeof buffer;
        if (read_exact(fd, buffer, chunk)) return -1;
        length -= chunk;
    }
    return 0;
}

int main(void) {
    unsigned char bytes[WIRE_HEADER];
    wire_header request;
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR || read_exact(WIRE_FD, bytes, sizeof bytes) ||
        !wire_decode(bytes, &request) || !wire_request_valid(&request)) return 1;

    unsigned char *html = malloc(request.length);
    if (html) {
        if (read_exact(WIRE_FD, html, request.length)) {
            free(html);
            return 1;
        }
    } else if (discard_exact(WIRE_FD, request.length)) return 1;
    if (!request_ended(WIRE_FD)) {
        free(html);
        return 1;
    }

    wire_header reply;
    uint32_t *pixels = render_paint(&request, html, &reply);
    free(html);
    wire_encode(bytes, &reply);
    int failed = write_exact(WIRE_FD, bytes, sizeof bytes);
    if (!failed && reply.kind == WIRE_FRAME)
        failed = write_exact(WIRE_FD, pixels, reply.length);
    free(pixels);
    return failed ? 1 : 0;
}
