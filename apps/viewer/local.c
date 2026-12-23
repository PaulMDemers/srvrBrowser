#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "local.h"
#if defined(__unix__) || defined(__APPLE__)
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

/* Descriptor-relative walking avoids pathname check/use races and rejects all
 * symlinks. Fail closed on platforms lacking the required POSIX interfaces. */
#if (defined(__unix__) || defined(__APPLE__)) && defined(O_NOFOLLOW) && defined(O_DIRECTORY) &&    \
    defined(O_CLOEXEC) && defined(AT_FDCWD)
int local_open_root(const char *path) {
    if (!path)
        return -1;
    return open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
}
int local_read(int root_fd, const char *path, size_t limit, unsigned char **data, size_t *length) {
    int current = -1, next = -1, result = -1;
    char *copy = NULL, *part, *slash;
    unsigned char *buffer = NULL;
    size_t used = 0, capacity = 0;
    struct stat st;
    if (!data || !length)
        return -1;
    *data = NULL;
    *length = 0;
    if (root_fd < 0 || !path || !*path || *path == '/')
        return -1;
    copy = strdup(path);
    if (!copy)
        goto done;
    current = dup(root_fd);
    if (current < 0)
        goto done;
    part = copy;
    for (;;) {
        slash = strchr(part, '/');
        if (slash)
            *slash = 0;
        if (!*part || !strcmp(part, ".") || !strcmp(part, "..") || strchr(part, '\\'))
            goto done;
        next = openat(current, part,
                      O_RDONLY | O_NOFOLLOW | O_CLOEXEC | (slash ? O_DIRECTORY : O_NONBLOCK));
        if (next < 0)
            goto done;
        close(current);
        current = next;
        next = -1;
        if (!slash)
            break;
        part = slash + 1;
    }
    if (fstat(current, &st) || !S_ISREG(st.st_mode) || st.st_size < 0 ||
        (uintmax_t)st.st_size > (uintmax_t)limit)
        goto done;
    /* Read one extra byte at the limit so a growing file cannot be truncated. */
    for (;;) {
        unsigned char probe;
        ssize_t n;
        if (used == limit) {
            do {
                n = read(current, &probe, 1);
            } while (n < 0 && errno == EINTR);
            if (n != 0)
                goto done;
            break;
        }
        if (used == capacity) {
            size_t new_capacity = capacity ? capacity : 4096;
            unsigned char *grown;
            if (capacity)
                new_capacity = capacity > SIZE_MAX / 2 ? SIZE_MAX : capacity * 2;
            if (new_capacity > limit)
                new_capacity = limit;
            grown = realloc(buffer, new_capacity);
            if (!grown)
                goto done;
            buffer = grown;
            capacity = new_capacity;
        }
        do {
            n = read(current, buffer + used, capacity - used);
        } while (n < 0 && errno == EINTR);
        if (n < 0)
            goto done;
        if (!n)
            break;
        used += (size_t)n;
    }
    if (!buffer) {
        buffer = malloc(1);
        if (!buffer)
            goto done;
    }
    *data = buffer;
    *length = used;
    buffer = NULL;
    result = 0;
done:
    if (next >= 0)
        close(next);
    if (current >= 0)
        close(current);
    free(buffer);
    free(copy);
    return result;
}
void local_close_root(int fd) {
    if (fd >= 0)
        close(fd);
}
#else
int local_open_root(const char *path) {
    (void)path;
    return -1;
}
int local_read(int root_fd, const char *path, size_t limit, unsigned char **data, size_t *length) {
    (void)root_fd;
    (void)path;
    (void)limit;
    if (data)
        *data = NULL;
    if (length)
        *length = 0;
    return -1;
}
void local_close_root(int fd) { (void)fd; }
#endif
