#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The original WPT compares seven computed width/height pairs; this adapter
 * additionally checks their expected 96px value and rendered box geometry. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing WPT element");
    return 0;
}
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_PUSH_CLIP && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    return NULL;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char html[8192];
    FILE *f = fopen(argv[1], "rb"); assert(f);
    size_t length = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f)); fclose(f); html[length] = 0;
    assert(strstr(html, "assert_equals(getComputedStyle(elem).width, getComputedStyle(elem).height"));
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 800));
    int errors = 0;
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, 800 * zoom));
        for (int i = 1; i <= 7; ++i) {
            char id[8]; snprintf(id, sizeof id, "t%d", i);
            size_t node = by_id(v, id);
            const sb_style *style = &v->doc.nodes[node].style;
            const sb_command *box = clip(v, node);
            /* Width=height mirrors WPT; 96px and box checks are adapter checks. */
            if (style->width != style->height || style->width != 96 ||
                !box || box->w != 96 * zoom || box->h != 96 * zoom) {
                fprintf(stderr, "%s at %d%%: computed %dx%d, box %dx%d; expected 96x96 CSS px\n",
                        id, zoom * 100, style->width, style->height,
                        box ? box->w : -1, box ? box->h : -1);
                ++errors;
            }
        }
    }
    sb_view_destroy(v);
    if (errors) fprintf(stderr, "%d absolute-length mismatches\n", errors);
    else puts("WPT seven computed-size comparisons and adapted geometry checks passed at 100% and 200%");
    return errors ? 1 : 0;
}
