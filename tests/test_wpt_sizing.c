#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Static geometry adapter for three pinned WPT testharness cases. Scripts are
 * not executed: the resize cases use fresh in-memory copies of the fixture. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static char *read_fixture(const char *root, const char *name) {
    char path[4096];
    int n = snprintf(path, sizeof path, "%s/%s", root, name);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *fp = fopen(path, "rb");
    assert(fp && !fseek(fp, 0, SEEK_END));
    long length = ftell(fp);
    assert(length > 0 && length < 65536 && !fseek(fp, 0, SEEK_SET));
    char *bytes = malloc((size_t)length + 1);
    assert(bytes && fread(bytes, 1, (size_t)length, fp) == (size_t)length && !fclose(fp));
    bytes[length] = 0;
    return bytes;
}
static sb_view *document(const char *html) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 800));
    return v;
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"fixture node missing"); return 0;
}
static const sb_command *command(const sb_view *v, size_t node, sb_op op) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == op)
            return &v->layout.commands[i];
    assert(!"fixture geometry missing"); return NULL;
}
static size_t element_child(const sb_view *v, size_t parent, size_t ordinal) {
    for (size_t n = v->doc.nodes[parent].first; n; n = v->doc.nodes[n].next)
        if (v->doc.nodes[n].tag && ordinal-- == 0) return n;
    assert(!"fixture child missing"); return 0;
}
static void precedence(const char *html) {
    sb_view *v = document(html);
    size_t outer = by_id(v, "outer"), inner = by_id(v, "inner");
    const sb_command *oc = command(v, outer, SB_PUSH_CLIP), *ic = command(v, inner, SB_PUSH_CLIP);
    const sb_command *of = command(v, outer, SB_FILL), *inf = command(v, inner, SB_FILL);
    assert(oc->w == 260 && ic->w == 260 && of->w == 260 && inf->w == 260);
    assert(of->color == 0x0000ff && inf->color == 0xff0000);
    sb_view_destroy(v);
}
static void percentage_minimum(const char *html) {
    sb_view *v = document(html);
    size_t container = by_id(v, "container"), child = element_child(v, container, 0);
    const sb_command *parent_clip = command(v, container, SB_PUSH_CLIP);
    const sb_command *child_clip = command(v, child, SB_PUSH_CLIP);
    const sb_command *red = command(v, container, SB_FILL), *green = command(v, child, SB_FILL);
    assert(parent_clip->w == 100 && child_clip->w == 100);
    assert(red->w == 100 && red->h == 100 && red->color == 0xff0000);
    assert(green->x == red->x && green->y == red->y && green->w == 100 && green->h == 100 &&
           green->color == 0x008000);
    sb_view_destroy(v);
}
static void percentage_padding(const char *fixture, int width, int expected) {
    char *html = malloc(strlen(fixture) + 1);
    assert(html);
    strcpy(html, fixture);
    char *override = strstr(html, "width:400px");
    assert(override && (width == 300 || width == 400 || width == 500));
    override[6] = (char)('0' + width / 100);
    sb_view *v = document(html);
    free(html);
    size_t container = by_id(v, "container"), stf = by_id(v, "stf");
    size_t first = element_child(v, stf, 0), second = element_child(v, stf, 1);
    const sb_command *outer = command(v, container, SB_PUSH_CLIP);
    const sb_command *content = command(v, stf, SB_PUSH_CLIP);
    const sb_command *a = command(v, first, SB_PUSH_CLIP), *b = command(v, second, SB_PUSH_CLIP);
    int padding = content->x - outer->x;
    assert(outer->w == width && padding == width / 5);
    assert(content->w == 100 && content->w + padding == expected);
    assert(v->doc.nodes[stf].style.border == 0 && v->doc.nodes[stf].style.padding[1] == 0);
    assert(a->x == content->x && b->x == content->x + 50 && a->y == b->y &&
           a->w == 50 && b->w == 50 && a->h == 100 && b->h == 100);
    sb_view_destroy(v);
}
int main(int argc, char **argv) {
    assert(argc == 2);
    char *a = read_fixture(argv[1], "min-width-max-width-precedence.html");
    char *b = read_fixture(argv[1], "percentage-min-width.html");
    char *c = read_fixture(argv[1], "fit-content-percentage-padding.html");
    precedence(a); percentage_minimum(b);
    percentage_padding(c, 400, 180); percentage_padding(c, 300, 160); percentage_padding(c, 500, 200);
    free(a); free(b); free(c);
    puts("WPT sizing geometry passed (5 static cases)");
    return 0;
}
