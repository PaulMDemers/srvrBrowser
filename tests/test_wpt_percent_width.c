#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* WPT's linked references contain external PNGs; check the original XHTML
 * fixture geometry directly, with no replacement of upstream input. */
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
static size_t id(const sb_view *v, const char *name) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].id, name)) return i;
    assert(!"missing WPT element"); return 0;
}
static const sb_command *fill(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_FILL)
            return &v->layout.commands[i];
    return NULL;
}
static int check(const char *directory, const char *name, int kind) {
    sb_view *v = page(directory, name);
    size_t blue_node, orange_node;
    if (kind == 0) {
        size_t parent = id(v, "div1"); blue_node = 0;
        for (size_t i = v->doc.nodes[parent].first; i; i = v->doc.nodes[i].next)
            if (v->doc.nodes[i].tag) { assert(!blue_node); blue_node = i; }
        assert(blue_node); orange_node = id(v, "div2");
    } else if (kind == 1) { blue_node = id(v, "div1"); orange_node = id(v, "div4"); }
    else { blue_node = id(v, "div2"); orange_node = id(v, "div3"); }
    int errors = 0;
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, zoom * 100) && !sb_view_layout(v, 800 * zoom));
        const sb_command *blue = fill(v, blue_node), *orange = fill(v, orange_node);
        if (!blue || !orange || blue->color != 0x0000ff || orange->color != 0xffa500 ||
            blue->transparency || orange->transparency ||
            blue->w != 96 * zoom || blue->h != 96 * zoom ||
            orange->w != 96 * zoom || orange->h != 96 * zoom ||
            orange->x != blue->x || orange->y != blue->y + 96 * zoom) {
            fprintf(stderr, "%s at %d%%: expected stacked 96px squares; got blue %dx%d and orange %dx%d, offset %d,%d\n",
                    name, 100 * zoom, blue ? blue->w : -1, blue ? blue->h : -1,
                    orange ? orange->w : -1, orange ? orange->h : -1,
                    blue && orange ? orange->x - blue->x : -9999,
                    blue && orange ? orange->y - blue->y : -9999);
            ++errors;
        }
    }
    sb_view_destroy(v); return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = check(argv[1], "width-percentage-001.xht", 0);
    errors += check(argv[1], "width-percentage-002.xht", 1);
    errors += check(argv[1], "min-width-percentage-001.xht", 2);
    errors += check(argv[1], "max-width-percentage-001.xht", 2);
    if (errors) fprintf(stderr, "%d WPT percentage-width mismatches\n", errors);
    else puts("WPT percentage-width geometry passed at 100% and 200%");
    return errors ? 1 : 0;
}
