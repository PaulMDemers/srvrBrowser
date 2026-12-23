#ifndef SB_URL_H
#define SB_URL_H
#include <stddef.h>
/* Validate a decoded canonical root-relative path of the given byte length. */
int sb_normalized_base(const char *path, size_t length);
/* Resolve a local reference into a decoded, root-relative UTF-8 path. */
int sb_resolve_path(const char *base, const char *href, char *out, size_t capacity);
#endif
