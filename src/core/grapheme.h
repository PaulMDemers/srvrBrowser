#ifndef SB_GRAPHEME_H
#define SB_GRAPHEME_H

#include <stddef.h>

/* Marks byte boundaries in a length + 1 array; returns -1 for invalid UTF-8. */
int sb_grapheme_boundaries(const char *text, size_t length, unsigned char *boundaries);

#endif
