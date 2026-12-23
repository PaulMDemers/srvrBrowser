#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 120));
    return v;
}
static size_t node_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}
static const sb_command *fill(const sb_view *v, const char *id) {
    size_t node = node_id(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_FILL && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void constraints_and_margins(void) {
    /* Values follow the CSS top/bottom margin equation, including negative
     * remaining space for auto margins and nearest-pixel half ties. */
    static const struct { const char *extra; int y, height; } cases[] = {
        {"", 10, 70},
        {"max-height:31px", 10, 31},
        {"height:31px", 10, 31},
        {"min-height:81px", 10, 81},
        {"height:0", 10, 0},
        {"margin:auto;max-height:31px", 30, 31},
        {"margin:auto;min-height:81px", 5, 81},
        {"margin:auto;height:0", 45, 0},
        {"margin:auto 0 3px;max-height:31px", 46, 31},
        {"margin:auto 0 3px;min-height:81px", -4, 81},
        {"margin:3px 0 auto;min-height:81px", 13, 81},
        {"margin:-2px 0 4px", 8, 68},
        {"padding:5px;border:2px solid black;box-sizing:border-box", 10, 70},
        {"top:90px", 90, 0}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<div style='position:relative;width:100px;height:100px'>"
            "<div id=abs style='position:absolute;left:0;top:10px;bottom:20px;"
            "width:20px;background:red;%s'></div></div>", cases[i].extra);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html);
        const sb_command *c = fill(v, "abs");
        if (c->y != cases[i].y || c->h != cases[i].height)
            fprintf(stderr, "inset case %zu: got y=%d h=%d, expected y=%d h=%d\n",
                    i, c->y, c->h, cases[i].y, cases[i].height);
        assert(c->y == cases[i].y && c->h == cases[i].height);
        sb_view_destroy(v);
    }
}
static void opposing_horizontal_insets(void) {
    static const struct { const char *extra; int x, width; } cases[] = {
        {"max-width:31px;margin:auto", 30, 31},
        {"min-width:81px;margin:auto", 10, 81},
        {"min-width:81px;margin:0 3px 0 auto", -4, 81}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        char html[512];
        int n = snprintf(html, sizeof html,
            "<div style='position:relative;width:100px;height:100px'>"
            "<div id=abs style='position:absolute;left:10px;right:20px;top:10px;bottom:20px;"
            "background:red;%s'></div></div>", cases[i].extra);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html);
        const sb_command *c = fill(v, "abs");
        if (c->x != cases[i].x || c->w != cases[i].width || c->y != 10 || c->h != 70)
            fprintf(stderr, "opposing inset case %zu: got %d,%d %dx%d\n", i, c->x, c->y, c->w, c->h);
        assert(c->x == cases[i].x && c->w == cases[i].width && c->y == 10 && c->h == 70);
        sb_view_destroy(v);
    }
}
static void nested_containers(void) {
    const char *flex = "<div style='position:relative;width:100px;height:100px'>"
        "<div id=abs style='position:absolute;top:10px;bottom:20px;left:0;width:80px;"
        "display:flex;flex-direction:column;justify-content:space-between;background:red'>"
        "<div id=a style='height:10px;background:blue'></div>"
        "<div id=b style='height:10px;background:green'></div></div></div>";
    sb_view *v = page(flex);
    assert(fill(v, "abs")->y == 10 && fill(v, "abs")->h == 70);
    assert(fill(v, "a")->y == 10 && fill(v, "b")->y == 70);
    sb_view_destroy(v);
    const char *grid = "<div style='position:relative;width:100px;height:100px'>"
        "<div id=abs style='position:absolute;top:10px;bottom:20px;left:0;width:80px;"
        "display:grid;grid-template-rows:20px 20px;align-content:space-between;background:red'>"
        "<div id=a style='height:10px;background:blue'></div>"
        "<div id=b style='height:10px;background:green'></div></div></div>";
    v = page(grid);
    assert(fill(v, "abs")->y == 10 && fill(v, "abs")->h == 70);
    assert(fill(v, "a")->y == 10 && fill(v, "b")->y == 60);
    sb_view_destroy(v);
}
static void later_height(void) {
    const char *html = "<div style='position:relative;width:100px'>"
        "<div id=abs style='position:absolute;top:10px;bottom:20px;left:0;"
        "width:80px;background:red'>Absolute</div>"
        "<div id=normal style='height:100px;background:blue'>Following</div></div>";
    sb_view *v = page(html);
    assert(fill(v, "normal")->y == 0 && fill(v, "normal")->h == 100);
    assert(fill(v, "abs")->y == 10 && fill(v, "abs")->h == 70);
    const char *text = sb_view_text(v), *first = strstr(text, "Absolute"), *second = strstr(text, "Following");
    assert(first && second && first < second);
    assert(sb_view_find(v, "Absolute", 0) && sb_view_find(v, "Following", 0));
    size_t offset = (size_t)(first - text), length = 0;
    assert(!sb_view_select(v, offset, offset + strlen("Absolute")));
    const char *selected = sb_view_selection(v, &length);
    assert(selected && length == strlen("Absolute") && !memcmp(selected, "Absolute", length));
    sb_view_destroy(v);
}
static void rollback(void) {
    const char *html = "<div style='position:relative;width:100px;height:100px'>"
        "<div style='position:absolute;top:10px;bottom:20px;width:20px;background:red'>A</div></div>";
    sb_view *v = page(html);
    assert(v->layout.count > 1);
    size_t used = v->used, count = v->layout.count;
    sb_command *commands = v->layout.commands;
    uint64_t reflows = v->reflows;
    char text[64];
    assert(strlen(sb_view_text(v)) < sizeof text);
    strcpy(text, sb_view_text(v));
    v->limits.commands = count - 1;
    assert(sb_view_layout(v, 100) == -1);
    assert(v->layout.commands == commands && v->layout.count == count && v->used == used &&
           v->layout.width == 120 && v->reflows == reflows && !strcmp(sb_view_text(v), text));
    sb_view_destroy(v);
}
int main(void) {
    constraints_and_margins();
    opposing_horizontal_insets();
    nested_containers();
    later_height();
    rollback();
    puts("absolute inset height passed");
    return 0;
}
