#ifndef TEST_RENDERER_PAINT_WORK_H
#define TEST_RENDERER_PAINT_WORK_H

#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* All layers overlap the viewport. The body establishes their containing
 * block and a visible 768px document height. */
static unsigned char *renderer_paint_page(size_t *length) {
    static const char prefix[] =
        "<style>body{height:768px;position:relative}"
        "div{position:absolute;left:0px;top:0;width:1024px;height:768px;"
        "background-color:#204060}</style><body>";
    static const char layer[] = "<div></div>";
    static const char suffix[] = "</body>";
    enum { LAYERS = 2048 };
    assert(length);
    *length = sizeof prefix - 1 + LAYERS * (sizeof layer - 1) + sizeof suffix - 1;
    unsigned char *page = malloc(*length + 1);
    assert(page);
    unsigned char *p = page;
    memcpy(p, prefix, sizeof prefix - 1);
    p += sizeof prefix - 1;
    for (int i = 0; i < LAYERS; ++i) {
        memcpy(p, layer, sizeof layer - 1);
        p += sizeof layer - 1;
    }
    memcpy(p, suffix, sizeof suffix);
    return page;
}
#endif
