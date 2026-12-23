#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "local.h"
#include <assert.h>
#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#if defined(__unix__) || defined(__APPLE__)
int main(void) {
    char root[] = "/tmp/srvr-site-XXXXXX", outside[] = "/tmp/srvr-outside-XXXXXX", path[512];
    int fd, file;
    unsigned char *bytes;
    size_t n;
    assert(mkdtemp(root));
    file = mkstemp(outside);
    assert(file >= 0 && write(file, "outside", 7) == 7);
    assert(close(file) == 0);
    snprintf(path, sizeof(path), "%s/sub", root);
    assert(mkdir(path, 0700) == 0);
    snprintf(path, sizeof(path), "%s/sub/a file", root);
    file = open(path, O_WRONLY | O_CREAT | O_EXCL, 0600);
    assert(file >= 0 && write(file, "hello", 5) == 5);
    close(file);
    snprintf(path, sizeof(path), "%s/link", root);
    assert(symlink("sub", path) == 0);
    snprintf(path, sizeof(path), "%s/sub/out", root);
    assert(symlink(outside, path) == 0);
    snprintf(path, sizeof(path), "%s/sub/pipe", root);
    assert(mkfifo(path, 0600) == 0);
    fd = local_open_root(root);
    assert(fd >= 0);
    assert(local_read(fd, "sub/a file", 5, &bytes, &n) == 0 && n == 5 &&
           !memcmp(bytes, "hello", 5));
    free(bytes);
    assert(local_read(fd, "sub/a file", 4, &bytes, &n) == -1 && !bytes && !n);
    assert(local_read(fd, "link/a file", 100, &bytes, &n) == -1);
    assert(local_read(fd, "sub/out", 100, &bytes, &n) == -1);
    assert(local_read(fd, "sub/pipe", 100, &bytes, &n) == -1);
    assert(local_read(fd, "../etc/passwd", 100, &bytes, &n) == -1);
    assert(local_read(fd, "/etc/passwd", 100, &bytes, &n) == -1);
    assert(local_read(fd, "sub", 100, &bytes, &n) == -1);
    assert(local_read(fd, "sub/missing", 100, &bytes, &n) == -1);
    local_close_root(fd);
    snprintf(path, sizeof(path), "%s/sub/out", root);
    assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/sub/pipe", root);
    assert(unlink(path) == 0);
    assert(unlink(outside) == 0);
    snprintf(path, sizeof(path), "%s/link", root);
    assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/sub/a file", root);
    assert(unlink(path) == 0);
    snprintf(path, sizeof(path), "%s/sub", root);
    assert(rmdir(path) == 0);
    assert(rmdir(root) == 0);
    puts("local file tests passed");
    return 0;
}

#else
int main(void) {
    unsigned char *bytes = (unsigned char *)1;
    size_t length = 1;
    assert(local_open_root("root") == -1);
    assert(local_read(-1, "file", 1, &bytes, &length) == -1);
    assert(bytes == NULL && length == 0);
    local_close_root(-1);
    return 0;
}
#endif
