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
    int inset[4], mask, percent, x, y;
} inset_case;

/* Expected values were measured in Chrome with horizontal LTR flow. */
static const inset_case cases[] = {
    {"a", "inset-inline:10px 20px", "", {0,20,0,10},10,0,10,0},
    {"b", "inset-block:3px 7px", "", {3,0,7,0},5,0,0,3},
    {"c", "left:3px!important;inset-inline:10px 20px", "", {0,20,0,3},10,0,3,0},
    {"d", "--p:10% -5px;inset-inline:var(--p)", "", {0,-5,0,1000},10,8,20,0},
    {"e", "inset:9px;inset-inline:var(--missing)", "", {9,0,9,0},5,0,0,9},
    {"f", "left:2px;inset-inline:5px nonsense", "", {0,0,0,2},8,0,2,0},
    {"g", "inset-inline-start:12px;inset-inline-end:-3px;inset-block-start:4px;inset-block-end:5px", "", {4,-3,5,12},15,0,12,4},
    {"h", "inset-inline:inherit;inset-block:inherit", "top:4px;right:6px;bottom:7px;left:8px", {4,6,7,8},15,0,8,4},
    {"i", "--p:7px 8px;inset-inline:var(--p)!important;left:1px;right:2px", "", {0,8,0,7},10,0,7,0},
    {"j", "inset-block:var(--missing,11px 13px)", "", {11,0,13,0},5,0,0,11},
    {"k", "inset:9px;--p:1px 2px 3px;inset-inline:var(--p)", "", {9,0,9,0},5,0,0,9},
    {"l", "inset-inline:10px 20px;left:3px;right:4px", "", {0,4,0,3},10,0,3,0},
    {"m", "left:3px!important;--p:10px 20px;inset-inline:var(--p)", "", {0,20,0,3},10,0,3,0},
    {"n", "inset-inline:auto 15px", "", {0,15,0,0},2,0,165,0},
    {"o", "inset-inline:var(--missing,inherit)", "top:4px;right:6px;bottom:7px;left:8px", {0,6,0,8},10,0,8,0},
    {"p", "inset-block:auto 5px", "", {0,0,5,0},4,0,0,85},
};

static void check_case(const inset_case *test) {
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}.host{position:relative;width:200px;height:100px;background:green}"
        ".box{position:absolute;width:20px;height:10px;background:red}</style>"
        "<div id=host class=host style='%s'><div id=box class=box style='%s'></div></div>",
        test->parent, test->declarations);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 240));
    size_t box = node_id(view, "box"), host = node_id(view, "host");
    const sb_style *style = &view->doc.nodes[box].style;
    if (style->inset_mask != test->mask || style->inset_percent != test->percent) {
        fprintf(stderr, "%s: mask=%u percent=%u expected %d %d\n", test->name,
                style->inset_mask, style->inset_percent, test->mask, test->percent);
        ++failures;
    }
    for (int side = 0; side < 4; ++side) {
        if (style->inset[side] != test->inset[side]) {
            fprintf(stderr, "%s side %d: got %d expected %d\n", test->name, side,
                    style->inset[side], test->inset[side]);
            ++failures;
        }
    }
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, 240 * zoom / 100));
        const sb_command *item = fill(view, box), *parent = fill(view, host);
        int scale = zoom / 100;
        if (item->x - parent->x != test->x * scale || item->y - parent->y != test->y * scale) {
            fprintf(stderr, "%s zoom %d: got (%d,%d), expected (%d,%d)\n", test->name, zoom,
                    item->x - parent->x, item->y - parent->y, test->x * scale, test->y * scale);
            ++failures;
        }
    }
    sb_view_destroy(view);
}

static void class_reflow(void) {
    const char html[] = "<style>body{margin:0}.host{position:relative;width:200px;height:100px;background:green}"
        ".box{--edges:10px 20px;inset-inline:var(--edges);position:absolute;"
        "width:20px;height:10px;background:red}.box.wide{--edges:40px 5px}</style>"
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
    class_reflow();
    if (failures) fprintf(stderr, "%d logical inset checks failed\n", failures);
    else puts("logical inset checks passed");
    return failures ? 1 : 0;
}
