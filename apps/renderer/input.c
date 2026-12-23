#define _DARWIN_C_SOURCE
#include "input.h"
#include "wire.h"
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Locate the companion in the trusted build directory, independent of the
 * current directory, argv[0], the HTML path and the user's search path. */
char *render_helper_path(void) {
    char local[PATH_MAX];
    uint32_t length = sizeof local;
    char *path = local;
    if (_NSGetExecutablePath(path, &length)) {
        path = malloc(length);
        if (!path) return NULL;
        if (_NSGetExecutablePath(path, &length)) {
            free(path);
            return NULL;
        }
    }
    char *resolved = realpath(path, NULL);
    if (path != local) free(path);
    if (!resolved) return NULL;
    char *slash = strrchr(resolved, '/');
    if (slash) *slash = 0;
    char *result = NULL;
    if (slash && asprintf(&result, "%s/srvr-renderer", resolved) < 0) result = NULL;
    free(resolved);
    return result;
}

char *render_document_path(const char *path) {
    if (!path || !*path || strnlen(path, PATH_MAX) == PATH_MAX) return NULL;
    if (*path == '/') return strdup(path);
    char cwd[PATH_MAX], absolute[PATH_MAX];
    if (!getcwd(cwd, sizeof cwd)) return NULL;
    int n = snprintf(absolute, sizeof absolute, "%s%s%s", cwd, !strcmp(cwd, "/") ? "" : "/", path);
    return n > 0 && (size_t)n < sizeof absolute ? strdup(absolute) : NULL;
}

unsigned char *render_load_file(const char *path, size_t *length) {
    if (!path || !length) return NULL;
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        st.st_size > WIRE_MAX_INPUT) {
        close(fd);
        return NULL;
    }
    FILE *file = fdopen(fd, "rb");
    if (!file) {
        close(fd);
        return NULL;
    }
    /* A short read during an in-place save must not become a smaller page.
     * An extra byte detects growth. Only inspect the descriptor we opened. */
    size_t size = (size_t)st.st_size;
    unsigned char *bytes = malloc(size + 1);
    if (bytes) {
        struct stat after;
        if (fread(bytes, 1, size + 1, file) != size || ferror(file) ||
            fstat(fd, &after) || after.st_size != st.st_size ||
            after.st_mtimespec.tv_sec != st.st_mtimespec.tv_sec ||
            after.st_mtimespec.tv_nsec != st.st_mtimespec.tv_nsec) {
            free(bytes);
            bytes = NULL;
        } else *length = size;
    }
    fclose(file);
    return bytes;
}
