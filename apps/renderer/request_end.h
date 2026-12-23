#ifndef SB_RENDERER_REQUEST_END_H
#define SB_RENDERER_REQUEST_END_H

#include <errno.h>
#include <poll.h>
#include <sys/socket.h>

/* After a large request on Darwin, a blocking read here can sleep until
 * interrupted even after the peer's half-close. Recheck nonblocking so a
 * missed wakeup cannot consume the host deadline. Only an actual EOF counts. */
static int request_ended(int fd) {
    for (;;) {
        unsigned char extra;
        ssize_t n = recv(fd, &extra, 1, MSG_DONTWAIT);
        if (n >= 0) return n == 0;
        if (errno == EINTR) continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK) return 0;
        struct pollfd event = {.fd = fd, .events = POLLIN};
        if (poll(&event, 1, 100) < 0 && errno != EINTR) return 0;
    }
}
#endif
