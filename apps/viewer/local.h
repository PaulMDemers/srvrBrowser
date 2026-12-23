#ifndef SB_VIEWER_LOCAL_H
#define SB_VIEWER_LOCAL_H
#include <stddef.h>
/* Open a selected root. Paths passed to local_read are decoded and relative.
 * Returned bytes are malloc-owned; caller frees them. */
int local_open_root(const char *path);
int local_read(int root_fd, const char *decoded_path, size_t limit, unsigned char **data,
               size_t *length);
void local_close_root(int fd);
#endif
