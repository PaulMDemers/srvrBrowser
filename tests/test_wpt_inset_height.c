#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* These pinned WPT references use external PNGs. Check the original test
 * documents' explicitly stated rectangle geometry without replacing them. */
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
    assert(!"missing WPT container");
    return 0;
}
static const sb_command *command(const sb_view *v, size_t node, sb_op op) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == op)
            return &v->layout.commands[i];
    return NULL;
}
static int check(const char *directory, const char *name, int top, int height) {
    sb_view *v = page(directory, name);
    size_t parent = by_id(v, "div1"), child = 0, count = 0;
    for (size_t i = v->doc.nodes[parent].first; i; i = v->doc.nodes[i].next)
        if (v->doc.nodes[i].tag) { child = i; ++count; }
    assert(count == 1 && !strcmp(v->doc.nodes[child].tag, "div"));
    int errors = 0;
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 800 * zoom));
        const sb_command *box = command(v, parent, SB_PUSH_CLIP);
        const sb_command *blue = command(v, child, SB_FILL);
        if (!box || !blue || blue->color != 0x0000ff || blue->transparency ||
            box->w != 288 * zoom || box->h != 288 * zoom ||
            blue->x != box->x || blue->y != box->y + top * zoom ||
            blue->w != 288 * zoom || blue->h != height * zoom) {
            fprintf(stderr, "%s at %d%%: expected content 288x288, blue 288x%d at y+%d; got %dx%d, %dx%d at (%d,%d)\n",
                    name, 100 * zoom, height, top,
                    box ? box->w : -1, box ? box->h : -1, blue ? blue->w : -1, blue ? blue->h : -1,
                    box && blue ? blue->x - box->x : -9999, box && blue ? blue->y - box->y : -9999);
            ++errors;
        }
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = check(argv[1], "absolute-non-replaced-height-011.xht", 96, 96);
    errors += check(argv[1], "absolute-non-replaced-max-height-011.xht", 120, 48);
    if (errors) fprintf(stderr, "%d inset-height geometry mismatches\n", errors);
    else puts("WPT inset-height geometry passed at 100% and 200%");
    return errors ? 1 : 0;
}
