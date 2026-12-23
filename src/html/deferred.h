#ifndef SB_HTML_DEFERRED_H
#define SB_HTML_DEFERRED_H

#include "core/internal.h"

enum { SB_DEFERRED_LIMIT = 8 };

typedef struct {
    char src[SB_DEFERRED_LIMIT][1024];
    size_t count;
    const char *error;
} sb_deferred;

int sb_parse_deferred(sb_document *doc, const unsigned char *bytes, size_t length,
                      sb_deferred *script);

#endif
