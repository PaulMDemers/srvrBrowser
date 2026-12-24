#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int failures;

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing fixture node");
    return 0;
}

static const sb_command *fill(const sb_view *view, size_t node) {
    for (size_t i = 0; i < view->layout.count; ++i)
        if (view->layout.commands[i].op == SB_FILL && view->layout.commands[i].node == node)
            return &view->layout.commands[i];
    assert(!"missing fixture fill");
    return NULL;
}

typedef struct {
    const char *name, *declarations, *parent;
    int margins[4], percent, x, y;
} margin_case;

/* Expected values were measured in Chrome with horizontal LTR flow. */
static const margin_case cases[] = {
    {"a", "margin-inline:10px 20px", "", {0,20,0,10}, 0,10,0},
    {"b", "margin-block:3px 7px", "", {3,0,7,0}, 0,0,3},
    {"c", "margin-left:3px!important;margin-inline:10px 20px", "", {0,20,0,3}, 0,3,0},
    {"d", "--m:10% -5px;margin-inline:var(--m)", "", {0,-5,0,10}, 8,20,0},
    {"e", "margin:9px;margin-inline:var(--missing)", "", {9,0,9,0}, 0,0,9},
    {"f", "margin-left:2px;margin-inline:5px 6px 7px", "", {0,0,0,2}, 0,2,0},
    {"g", "margin-inline:auto", "", {0,SB_MARGIN_AUTO,0,SB_MARGIN_AUTO}, 0,90,0},
    {"h", "margin-inline-start:12px;margin-inline-end:-3px;margin-block-start:4px;margin-block-end:5px", "", {4,-3,5,12}, 0,12,4},
    {"i", "margin-inline:inherit;margin-block:inherit", "margin:4px 6px", {4,6,4,6}, 0,6,4},
    {"j", "--m:7px 8px;margin-inline:var(--m)!important;margin-left:1px;margin-right:2px", "", {0,8,0,7}, 0,7,0},
    {"k", "margin-inline:var(--missing,11px 13px)", "", {0,13,0,11}, 0,11,0},
    {"l", "margin-inline-start:var(--missing,-6px);margin-right:2px", "", {0,2,0,-6}, 0,-6,0},
    {"m", "margin:9px;--m:1px 2px 3px;margin-inline:var(--m)", "", {9,0,9,0}, 0,0,9},
    {"n", "--m:4px 6px;margin-block:var(--m)", "", {4,0,6,0}, 0,0,4},
    {"o", "margin-inline:10px 20px;margin-left:3px;margin-right:4px", "", {0,4,0,3}, 0,3,0},
    {"p", "margin-left:3px!important;--m:10px 20px;margin-inline:var(--m)", "", {0,20,0,3}, 0,3,0},
    {"q", "margin-left:2px;margin-right:3px;margin-inline:10px nonsense", "", {0,3,0,2}, 0,2,0},
    {"r", "margin-inline:var(--missing,inherit)", "margin:4px 6px", {0,6,0,6}, 0,6,0},
};

static void check_case(const margin_case *test) {
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}.host{display:flex;width:200px;height:30px;background:green}"
        ".box{width:20px;height:10px;background:red}</style>"
        "<div id=host class=host style='%s'><div id=box class=box style='%s'></div></div>",
        test->parent, test->declarations);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 240));
    size_t box = node_id(view, "box"), host = node_id(view, "host");
    const sb_style *style = &view->doc.nodes[box].style;
    for (int side = 0; side < 4; ++side) {
        if (style->margin[side] != test->margins[side] ||
            !!(style->margin_percent & (1u << side)) != !!(test->percent & (1u << side))) {
            fprintf(stderr, "%s margin side %d: got %d percent %d, expected %d percent %d\n",
                    test->name, side, style->margin[side], !!(style->margin_percent & (1u << side)),
                    test->margins[side], !!(test->percent & (1u << side)));
            ++failures;
        }
    }
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, 240 * zoom / 100));
        const sb_command *item = fill(view, box), *parent = fill(view, host);
        int x = item->x - parent->x, y = item->y - parent->y;
        if (x != test->x * zoom / 100 || y != test->y * zoom / 100) {
            fprintf(stderr, "%s zoom %d: got (%d,%d), expected (%d,%d)\n", test->name, zoom,
                    x, y, test->x * zoom / 100, test->y * zoom / 100);
            ++failures;
        }
    }
    sb_view_destroy(view);
}

static void framing_reset(void) {
    const char html[] = "<style>body{margin-block:0;margin-inline:0;padding:18px}"
        "main{max-width:540px;margin:0 auto}"
        "figure{margin-block:0;margin-inline:0}"
        "#box{width:100%;height:10px;background:red}</style>"
        "<main><figure><div id=box></div></figure></main>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)));
    size_t box = node_id(view, "box");
    const int widths[] = {320, 800};
    const int expected_x[] = {18, 130};
    const int expected_width[] = {284, 540};
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; ++i) {
        assert(!sb_view_layout(view, widths[i]));
        const sb_command *item = fill(view, box);
        if (item->x != expected_x[i] || item->w != expected_width[i]) {
            fprintf(stderr, "framing %d: got x=%d width=%d, expected x=%d width=%d\n",
                    widths[i], item->x, item->w, expected_x[i], expected_width[i]);
            ++failures;
        }
    }
    sb_view_destroy(view);
}

static void class_reflow(void) {
    const char html[] = "<style>body{margin:0}.host{display:flex;width:200px;height:30px;background:green}"
        ".box{--edges:10px 20px;margin-inline:var(--edges);width:20px;height:10px;background:red}"
        ".box.wide{--edges:40px 5px}</style>"
        "<div id=host class=host><div id=box class=box></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 240));
    size_t box = node_id(view, "box"), host = node_id(view, "host");
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, 240 * zoom / 100));
        for (int state = 0; state < 3; ++state) {
            if (state) assert(!sb_document_update(view, box, state == 1 ? "box wide" : "box", NULL));
            const sb_command *item = fill(view, box), *parent = fill(view, host);
            int expected = (state == 1 ? 40 : 10) * zoom / 100;
            if (item->x - parent->x != expected) {
                fprintf(stderr, "class zoom %d state %d: got x=%d, expected %d\n",
                        zoom, state, item->x - parent->x, expected);
                ++failures;
            }
        }
    }
    sb_view_destroy(view);
}

int main(void) {
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) check_case(&cases[i]);
    framing_reset();
    class_reflow();
    if (failures) fprintf(stderr, "%d logical margin checks failed\n", failures);
    else puts("logical margin checks passed");
    return failures ? 1 : 0;
}
