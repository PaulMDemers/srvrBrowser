#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Geometry adapters for two pinned manual tests. The WPT files are read
 * unchanged; their displayed instructions determine the expected positions. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *directory, const char *name) {
    char path[2048], html[8192];
    int n = snprintf(path, sizeof path, "%s/%s", directory, name);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(html, 1, sizeof html - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[length] = 0;
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 800));
    return v;
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing fixture element");
    return 0;
}
static const sb_command *background(const sb_view *v, const char *id, uint32_t color) {
    size_t node = by_id(v, id);
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_FILL && c->node == node && c->color == color) return c;
    }
    assert(!"missing fixture fill");
    return NULL;
}
static const sb_command *word(const sb_view *v, const char *id, const char *text) {
    size_t parent = by_id(v, id);
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_TEXT && c->text && !strcmp(c->text, text) &&
            c->node < v->doc.count && v->doc.nodes[c->node].parent == parent) return c;
    }
    assert(!"missing fixture text");
    return NULL;
}
static void colored_rectangles(const char *directory) {
    sb_view *v = page(directory, "order-001.htm");
    const sb_command *box = background(v, "flexbox", 0xff0000);
    const sb_command *orange = background(v, "flexItem1", 0xffa500);
    const sb_command *blue = background(v, "flexItem2", 0x0000ff);
    assert(box->w == 300 && box->h == 100);
    assert(blue->x == box->x && blue->y == box->y && blue->w == 150 && blue->h == 100);
    assert(orange->x == box->x + 150 && orange->y == box->y && orange->w == 150 && orange->h == 100);
    sb_view_destroy(v);
}
static void ordered_text(const char *directory) {
    sb_view *v = page(directory, "flexbox-order-from-lowest.html");
    const sb_command *first = word(v, "leftmost", "First,");
    const sb_command *second = word(v, "middle", "Second,");
    const sb_command *third = word(v, "rightmost", "Third");
    assert(first->y == second->y && second->y == third->y);
    assert(second->x == first->x + first->w && third->x == second->x + second->w);
    assert(v->doc.nodes[by_id(v, "leftmost")].style.order == -1 &&
           v->doc.nodes[by_id(v, "middle")].style.order == 0 &&
           v->doc.nodes[by_id(v, "rightmost")].style.order == 1);
    sb_view_destroy(v);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    colored_rectangles(argv[1]);
    ordered_text(argv[1]);
    puts("WPT manual order geometry passed");
    return 0;
}
