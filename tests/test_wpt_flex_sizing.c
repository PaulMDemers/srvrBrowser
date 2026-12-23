#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Check the flex geometry in the unchanged WPT pages directly. Their XHTML
 * reference and negative-margin covers are outside this adapter's scope. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *directory, const char *name, int scale) {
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
    assert(v && !sb_view_load_html(v, html, length) &&
           !sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
    return v;
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing fixture element");
    return 0;
}
static const sb_command *fill(const sb_view *v, const char *id, uint32_t color) {
    size_t node = by_id(v, id);
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_FILL && c->node == node && c->color == color && !c->transparency) return c;
    }
    assert(!"missing fixture fill");
    return NULL;
}
static const sb_command *clip(const sb_view *v, const char *id) {
    size_t node = by_id(v, id);
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->op == SB_PUSH_CLIP && c->node == node) return c;
    }
    assert(!"missing fixture clip");
    return NULL;
}
static void rect(const sb_command *c, const sb_command *box, int x, int w, int scale) {
    assert(c->x == box->x + x * scale && c->y == box->y &&
           c->w == w * scale && c->h == 100 * scale);
}
static void basis(const char *directory, const char *name, int test_x, int ref_x, int scale) {
    sb_view *v = page(directory, name, scale);
    const sb_command *box = fill(v, "container", 0xff0000);
    assert(box->w == 100 * scale && box->h == 100 * scale);
    rect(fill(v, "test", 0x008000), box, test_x, 60, scale);
    rect(fill(v, "ref", 0x008000), box, ref_x, 40, scale);
    sb_view_destroy(v);
}
static void zero_basis(const char *directory, int scale) {
    sb_view *v = page(directory, "flex-basis-005.html", scale);
    const sb_command *box = fill(v, "container", 0x008000);
    assert(box->w == 100 * scale && box->h == 100 * scale);
    rect(fill(v, "test", 0xff0000), box, 0, 0, scale);
    sb_view_destroy(v);
}
static void grow(const char *directory, int scale) {
    sb_view *v = page(directory, "flex-grow-002.html", scale);
    const sb_command *box = fill(v, "container", 0xff0000);
    assert(box->w == 100 * scale && box->h == 100 * scale);
    rect(fill(v, "test1", 0x008000), box, 0, 60, scale);
    rect(fill(v, "test2", 0x008000), box, 60, 20, scale);
    rect(clip(v, "test3"), box, 80, 20, scale);
    sb_view_destroy(v);
}
static void shrink(const char *directory, const char *name, int box_width, int first_width, int second_width, int scale) {
    sb_view *v = page(directory, name, scale);
    const sb_command *box = fill(v, "container", 0xff0000);
    assert(box->w == box_width * scale && box->h == 100 * scale);
    rect(clip(v, "test1"), box, 0, first_width, scale);
    rect(fill(v, "test2", 0x008000), box, first_width, second_width, scale);
    sb_view_destroy(v);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    for (int scale = 1; scale <= 2; ++scale) {
        basis(argv[1], "flex-basis-001.html", 0, 60, scale);
        zero_basis(argv[1], scale);
        basis(argv[1], "flex-basis-008.html", 40, 0, scale);
        grow(argv[1], scale);
        shrink(argv[1], "flex-shrink-001.html", 100, 60, 40, scale);
        shrink(argv[1], "flex-shrink-005.html", 50, 50, 50, scale);
    }
    puts("WPT flex sizing geometry passed");
    return 0;
}
