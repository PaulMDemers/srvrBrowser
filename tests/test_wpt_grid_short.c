#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Static adaptation of the six original check-layout assertions. Exact
 * pinned support styles replace their links in place; no scripts execute. */
static size_t read_file(const char *root, const char *path, char *out, size_t capacity) {
    char filename[2048];
    int n = snprintf(filename, sizeof filename, "%s/%s", root, path);
    assert(n > 0 && (size_t)n < sizeof filename);
    FILE *f = fopen(filename, "rb");
    assert(f);
    size_t length = fread(out, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    out[length] = 0;
    return length;
}
static size_t inline_sheet(char *out, size_t cap, const char *input, const char *link, const char *css) {
    const char *at = strstr(input, link);
    assert(at && !strstr(at + strlen(link), link));
    size_t prefix = (size_t)(at - input), size = strlen(css), suffix = strlen(at + strlen(link));
    size_t total = prefix + 7 + size + 8 + suffix;
    assert(total < cap);
    memcpy(out, input, prefix);
    memcpy(out + prefix, "<style>", 7);
    memcpy(out + prefix + 7, css, size);
    memcpy(out + prefix + 7 + size, "</style>", 8);
    memcpy(out + prefix + 7 + size + 8, at + strlen(link), suffix);
    out[total] = 0;
    return total;
}
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_PUSH_CLIP)
            return &v->layout.commands[i];
    return NULL;
}
static int expected(const sb_node *node, const char *name) {
    for (const sb_attr *a = node->attributes; a; a = a->next) {
        if (!strcmp(a->name, name)) {
            char *end;
            long value = strtol(a->value, &end, 10);
            assert(*a->value && !*end && value >= 0 && value <= 10000);
            return (int)value;
        }
    }
    assert(!"missing WPT geometry annotation");
    return 0;
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char html[8192], grid_css[8192], align_css[16384], first[24576], adapted[49152];
    read_file(argv[1], "css/css-grid/grid-definition/flex-content-distribution-001.html", html, sizeof html);
    read_file(argv[1], "css/support/grid.css", grid_css, sizeof grid_css);
    read_file(argv[1], "css/support/alignment.css", align_css, sizeof align_css);
    inline_sheet(first, sizeof first, html, "<link rel=\"stylesheet\" href=\"/css/support/grid.css\">", grid_css);
    size_t length = inline_sheet(adapted, sizeof adapted, first,
                                 "<link rel=\"stylesheet\" href=\"/css/support/alignment.css\">", align_css);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, adapted, length));
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        size_t count = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *node = &v->doc.nodes[i];
            if (!node->tag || strcmp(node->tag, "div") ||
                (strcmp(node->classes, "item") && strcmp(node->classes, "item2"))) continue;
            assert(count < 6);
            size_t parent_node = node->parent;
            assert(parent_node && !strncmp(v->doc.nodes[parent_node].classes, "grid ", 5));
            const sb_command *parent = clip(v, parent_node), *box = clip(v, i);
            int x = expected(node, "data-offset-x"), y = expected(node, "data-offset-y");
            int w = expected(node, "data-expected-width"), h = expected(node, "data-expected-height");
            int dx = x * scale, dy = y * scale;
            if (strstr(v->doc.nodes[parent_node].classes, "justifyContentCenter")) {
                /* The original offsetLeft annotation rounds 7.5 CSS px to 8;
                 * at 200%, the corresponding device-pixel offset is 15. */
                assert(x == (50 - w + 1) / 2);
                dx = ((50 - w) * scale + 1) / 2;
            }
            if (!parent || !box || parent->w != 50 * scale || parent->h != 100 * scale ||
                box->w != w * scale || box->h != h * scale ||
                box->x != parent->x + dx || box->y != parent->y + dy) {
                fprintf(stderr, "grid shorthand case %zu at %d%%: expected offset %d,%d size %dx%d, got %d,%d %dx%d\n",
                        count, scale * 100, dx, dy, w * scale, h * scale,
                        parent && box ? box->x - parent->x : -9999,
                        parent && box ? box->y - parent->y : -9999,
                        box ? box->w : -1, box ? box->h : -1);
                ++errors;
            }
            ++count;
        }
        assert(count == 6);
    }
    sb_view_destroy(v);
    if (errors) fprintf(stderr, "%d WPT grid shorthand geometry mismatches\n", errors);
    else puts("WPT grid shorthand: 6 annotated items at 100% and 200%");
    return errors ? 1 : 0;
}
