#ifndef SB_HTTPS_URL_H
#define SB_HTTPS_URL_H
#include <stddef.h>
/* Paths are decoded canonical UTF-8 site-root-relative file paths, without a
 * leading slash. Inputs are limited to 4096 bytes. Output is unchanged on
 * failure. Fragments are stripped; the site owns same-document navigation. */
int sb_https_resolve(unsigned port, const char *base, const char *href, char *out, size_t capacity);
int sb_https_format(unsigned port, const char *path, char *out, size_t capacity);
#endif
