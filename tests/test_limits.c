#include "core/internal.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    int mode = ctx ? *(int *)ctx : 0;
    sb_metrics m = { (int)strlen(text) * 5, size == 20 ? 15 : 12,
                     size == 20 ? 5 : 4 };
    if (mode == 1) m.width = -1;
    if (mode == 2 && *text) m.width = INT_MAX;
    return m;
}
static int load_with(sb_limits limits, const char *html, int layout) {
    sb_view *v = sb_view_create(measure, NULL, &limits);
    int rc;
    assert(v);
    rc = sb_view_load_html(v, html, strlen(html));
    if (!rc && layout) rc = sb_view_layout(v, 80);
    if (rc) assert(*sb_view_error(v));
    sb_view_destroy(v);
    return rc;
}
static void lifecycle(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    int i;
    assert(v && !sb_view_create(NULL, NULL, NULL));
    assert(sb_view_layout(v, 80) == -1);
    assert(sb_view_load_html(v, NULL, 1) == -1);
    assert(sb_view_load_html(v, NULL, 0) == 0);
    assert(sb_view_layout(v, 80) == 0 && sb_view_height(v) == 0);
    for (i = 0; i < 30; ++i) {
        assert(sb_view_load_html(v, "<p>hello</p>", 12) == 0);
        assert(sb_view_height(v) == 16);
        assert(sb_view_load_html(v, "", 0) == 0);
        assert(sb_view_height(v) == 0);
    }
    sb_view_destroy(v);
    sb_view_destroy(NULL);
}
static void input_limit(void) {
    sb_limits limits = sb_default_limits();
    size_t n = limits.input_bytes;
    char *input = malloc(n + 1);
    sb_view *v;
    assert(input);
    memset(input, ' ', n + 1);
    v = sb_view_create(measure, NULL, &limits);
    assert(v);
    assert(sb_view_load_html(v, input, n) == 0);
    assert(sb_view_load_html(v, input, n + 1) == -1);
    assert(strstr(sb_view_error(v), "limit"));
    sb_view_destroy(v);
    free(input);
}
static void configured_limits(void) {
    const char *html = "<style>p{color:#123456}div{color:#abcdef}</style><div><p>x</p></div>";
    sb_limits limits = sb_default_limits();
    sb_view *v = sb_view_create(measure, NULL, &limits);
    size_t nodes, commands, depth;
    assert(v && sb_view_load_html(v, html, strlen(html)) == 0);
    nodes = v->doc.count;
    assert(sb_view_layout(v, 80) == 0);
    commands = v->layout.count;
    sb_view_destroy(v);

    limits.nodes = nodes;
    assert(load_with(limits, html, 0) == 0);
    limits.nodes = nodes - 1;
    assert(load_with(limits, html, 0) == -1);
    limits = sb_default_limits();
    limits.commands = commands;
    assert(load_with(limits, html, 1) == 0);
    limits.commands = commands - 1;
    assert(load_with(limits, html, 1) == -1);
    limits = sb_default_limits();
    limits.rules = 2;
    assert(load_with(limits, html, 0) == 0);
    limits.rules = 1;
    assert(load_with(limits, html, 0) == -1);

    /* The minimum stack capacity reflects the parser's wrapper entries. */
    limits = sb_default_limits();
    for (depth = 2; depth <= 128; ++depth) {
        limits.depth = depth;
        if (load_with(limits, html, 0) == 0) break;
    }
    assert(depth > 2 && depth <= 128);
    limits.depth = depth - 1;
    assert(load_with(limits, html, 0) == -1);
    limits.depth = 129;
    assert(!sb_view_create(measure, NULL, &limits));
}
static void memory_limit(void) {
    sb_limits limits = sb_default_limits();
    size_t n;
    const char *html = "<p>x</p>";
    /* Find the actual allocation boundary; allocator slab sizes are private. */
    for (n = sizeof(sb_view); n < 32768; ++n) {
        limits.memory_bytes = n;
        if (load_with(limits, html, 1) == 0) break;
    }
    assert(n > sizeof(sb_view) && n < 32768);
    limits.memory_bytes = n - 1;
    assert(load_with(limits, html, 1) == -1);
    limits.memory_bytes = sizeof(sb_view) - 1;
    assert(!sb_view_create(measure, NULL, &limits));
}
static void preservation(void) {
    int mode = 0;
    const char *html = "<title>Old</title><div style='padding:1px'>a</div>";
    sb_view *v = sb_view_create(measure, &mode, NULL);
    sb_node *nodes;
    sb_command *commands;
    size_t used, count;
    int height;
    assert(v && sb_view_load_html(v, html, strlen(html)) == 0);
    assert(sb_view_layout(v, 80) == 0);
    nodes = v->doc.nodes; commands = v->layout.commands; used = v->used;
    count = v->layout.count; height = v->layout.height;
    v->limits.input_bytes = 1;
    assert(sb_view_load_html(v, "too long", 8) == -1);
    assert(v->doc.nodes == nodes && v->layout.commands == commands && v->used == used);
    assert(v->layout.count == count && v->layout.height == height && !strcmp(sb_view_title(v), "Old"));
    v->limits.input_bytes = sb_default_limits().input_bytes;
    v->limits.commands = 1;
    assert(sb_view_load_html(v, "<p>replacement</p>", 18) == -1);
    assert(v->doc.nodes == nodes && v->layout.commands == commands && v->used == used);
    v->limits.commands = sb_default_limits().commands;
    assert(sb_view_layout(v, 0) == -1 && v->used == used);
    mode = 1;
    assert(sb_view_layout(v, 81) == -1);
    assert(v->doc.nodes == nodes && v->layout.commands == commands && v->used == used);
    mode = 2;
    assert(sb_view_layout(v, 81) == -1);
    assert(v->doc.nodes == nodes && v->layout.commands == commands && v->used == used);
    assert(v->layout.width == 80 && v->layout.height == height && v->layout.count == count);
    mode = 0;
    assert(sb_view_layout(v, 81) == 0);
    sb_view_destroy(v);
}
int main(void) {
    lifecycle(); input_limit(); configured_limits(); memory_limit(); preservation();
    puts("limit checks passed");
    return 0;
}
