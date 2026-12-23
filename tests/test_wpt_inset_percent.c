#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The pinned references use external images. Adapt the original XHTML
 * fixtures' stated box geometry without modifying their contents. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static sb_view *page(const char *directory, const char *name) {
    char path[2048], html[8192];
    int n = snprintf(path, sizeof path, "%s/%s", directory, name);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb"); assert(f);
    size_t length = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f)); fclose(f); html[length] = 0;
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_xhtml(v, html, length) && !sb_view_layout(v, 800));
    return v;
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing WPT element");
    return 0;
}
static const sb_command *command(const sb_view *v, size_t node, sb_op op) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == op)
            return &v->layout.commands[i];
    return NULL;
}
static int check(const char *directory, const char *name, int side) {
    sb_view *v = page(directory, name);
    size_t parent = by_id(v, "div1"), target = 0, reference = 0, count = 0;
    if (side >= 2) { target = by_id(v, "test"); reference = by_id(v, "reference"); }
    else for (size_t i = v->doc.nodes[parent].first; i; i = v->doc.nodes[i].next)
        if (v->doc.nodes[i].tag) { target = i; ++count; }
    assert(target && (side >= 2 || count == 1));
    int errors = 0;
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 800 * zoom));
        const sb_command *box = command(v, parent, SB_PUSH_CLIP);
        const sb_command *fill = command(v, target, SB_FILL);
        const sb_command *red = reference ? command(v, reference, SB_FILL) : NULL;
        /* left uses 25px padding: clip is content box but the percentage
         * resolves against the 100px-wide padding box. */
        int x = side == 0 ? 25 : 0;
        int y = side == 0 ? -25 : side == 2 ? 100 : side == 3 ? 50 : 0;
        int w = side == 0 ? 50 : 100, h = side == 0 ? 150 : 200;
        uint32_t color = side < 2 ? 0x0000ff : 0x008000;
        if (!box || !fill || box->w != w * zoom || box->h != h * zoom ||
            fill->color != color || fill->transparency || fill->w != 50 * zoom || fill->h != 50 * zoom ||
            fill->x != box->x + x * zoom || fill->y != box->y + y * zoom ||
            (reference && (!red || red->color != 0xff0000 || red->x != fill->x || red->y != fill->y ||
                           red->w != fill->w || red->h != fill->h))) {
            fprintf(stderr, "%s at %d%%: expected %dx%d square at content offset (%d,%d); got (%d,%d) %dx%d\n",
                    name, 100 * zoom, 50 * zoom, 50 * zoom, x * zoom, y * zoom,
                    box && fill ? fill->x - box->x : -9999, box && fill ? fill->y - box->y : -9999,
                    fill ? fill->w : -1, fill ? fill->h : -1);
            ++errors;
        }
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = check(argv[1], "left-offset-percentage-001.xht", 0);
    errors += check(argv[1], "right-offset-percentage-001.xht", 1);
    errors += check(argv[1], "top-offset-percentage-001.xht", 2);
    errors += check(argv[1], "bottom-offset-percentage-001.xht", 3);
    if (errors) fprintf(stderr, "%d percentage-inset geometry mismatches\n", errors);
    else puts("WPT percentage-inset geometry passed at 100% and 200%");
    return errors ? 1 : 0;
}
