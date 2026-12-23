#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* The original WPT references use external PNGs. Check each original XHTML
 * page's blue and orange box geometry directly instead of executing scripts. */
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
static int check(const char *directory, const char *name, int absolute_case) {
    sb_view *v = page(directory, name);
    size_t parent = by_id(v, "div1"), blue_node = by_id(v, "div2");
    size_t orange_node = by_id(v, absolute_case ? "div4" : "div3");
    int errors = 0;
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 800 * zoom));
        const sb_command *box = command(v, parent, SB_PUSH_CLIP);
        const sb_command *blue = command(v, blue_node, SB_FILL);
        const sb_command *orange = command(v, orange_node, SB_FILL);
        if (!box || !blue || !orange || box->h != 192 * zoom ||
            blue->color != 0x0000ff || orange->color != 0xffa500 ||
            blue->transparency || orange->transparency ||
            blue->x != box->x || blue->y != box->y ||
            blue->w != 96 * zoom || blue->h != 96 * zoom ||
            orange->x != box->x + 96 * zoom || orange->y != box->y ||
            orange->w != 96 * zoom || orange->h != 96 * zoom) {
            fprintf(stderr, "%s at %d%%: expected 96px blue/orange squares, got parent height %d, blue %dx%d and orange %dx%d\n",
                    name, 100 * zoom, box ? box->h : -1,
                    blue ? blue->w : -1, blue ? blue->h : -1,
                    orange ? orange->w : -1, orange ? orange->h : -1);
            ++errors;
        }
    }
    sb_view_destroy(v);
    return errors;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = check(argv[1], "height-percentage-001.xht", 0);
    errors += check(argv[1], "height-percentage-004.xht", 1);
    errors += check(argv[1], "max-height-percentage-001.xht", 0);
    errors += check(argv[1], "min-height-percentage-001.xht", 0);
    if (errors) fprintf(stderr, "%d WPT percentage-height mismatches\n", errors);
    else puts("WPT percentage-height geometry passed at 100% and 200%");
    return errors ? 1 : 0;
}
