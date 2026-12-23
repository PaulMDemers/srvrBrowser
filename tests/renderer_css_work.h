#ifndef TEST_RENDERER_CSS_WORK_H
#define TEST_RENDERER_CSS_WORK_H

#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* All individual input, node, rule and selector-list limits are respected.
 * Even a miss visits 2,048 selectors for each of the 2,048 paragraphs. */
static unsigned char *renderer_css_page(size_t *length) {
    static const char group[] =
        ".a,.b,.c,.d,.e,.f,.g,.h,.i,.j,.k,.l,.m,.n,.o,.p,"
        ".q,.r,.s,.t,.u,.v,.w,.x,.y,.z,.aa,.bb,.cc,.dd,.ee,.ff{color:#174e3a}";
    static const char row[] = "<p class='reading list'>Article</p>";
    *length = sizeof("<style></style>") - 1 + 64 * (sizeof group - 1) + 2048 * (sizeof row - 1);
    unsigned char *html = malloc(*length + 1);
    assert(html);
    unsigned char *p = html;
    memcpy(p, "<style>", 7);
    p += 7;
    for (int i = 0; i < 64; ++i) {
        memcpy(p, group, sizeof group - 1);
        p += sizeof group - 1;
    }
    memcpy(p, "</style>", 8);
    p += 8;
    for (int i = 0; i < 2048; ++i) {
        memcpy(p, row, sizeof row - 1);
        p += sizeof row - 1;
    }
    assert(p == html + *length);
    *p = 0;
    return html;
}
#endif
