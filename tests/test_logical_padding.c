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
    int left, top, width, height;
} padding_case;

/* Expected geometry was measured in Chrome with horizontal LTR flow. */
static const padding_case cases[] = {
    {"a", "padding-inline:10px 20px", "", 10,0,50,10},
    {"b", "padding-block:3px 7px", "", 0,3,20,20},
    {"c", "padding-left:3px!important;padding-inline:10px 20px", "", 3,0,43,10},
    {"d", "--p:10% 5px;padding-inline:var(--p)", "", 20,0,45,10},
    {"e", "padding:9px;padding-inline:var(--missing)", "", 0,9,20,28},
    {"f", "padding-left:2px;padding-inline:5px -6px", "", 2,0,22,10},
    {"g", "padding-inline-start:12px;padding-inline-end:3px;padding-block-start:4px;padding-block-end:5px", "", 12,4,35,19},
    {"h", "padding-inline:inherit;padding-block:inherit", "padding:4px 6px", 6,4,32,18},
    {"i", "--p:7px 8px;padding-inline:var(--p)!important;padding-left:1px;padding-right:2px", "", 7,0,35,10},
    {"j", "padding-block:var(--missing,11px 13px)", "", 0,11,20,34},
    {"k", "padding:9px;--p:1px -2px;padding-inline:var(--p)", "", 0,9,20,28},
    {"l", "padding-inline:10px 20px;padding-left:3px;padding-right:4px", "", 3,0,27,10},
    {"m", "padding-left:3px!important;--p:10px 20px;padding-inline:var(--p)", "", 3,0,43,10},
    {"n", "padding-left:2px;padding-right:3px;padding-inline:10px 20px 30px", "", 2,0,25,10},
    {"o", "padding-inline:var(--missing,inherit)", "padding:4px 6px", 6,0,32,10},
};

static void check_case(const padding_case *test) {
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}.host{width:200px;background:blue}"
        ".box{width:20px;height:10px;background:green}.inside{width:20px;height:10px;background:red}</style>"
        "<div class=host style='%s'><div id=box class=box style='%s'><div id=inside class=inside></div></div></div>",
        test->parent, test->declarations);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 240));
    size_t box = node_id(view, "box"), inside = node_id(view, "inside");
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, 240 * zoom / 100));
        const sb_command *outer = fill(view, box), *inner = fill(view, inside);
        int scale = zoom / 100;
        if (inner->x - outer->x != test->left * scale || inner->y - outer->y != test->top * scale ||
            outer->w != test->width * scale || outer->h != test->height * scale) {
            fprintf(stderr, "%s zoom %d: got (%d,%d,%d,%d), expected (%d,%d,%d,%d)\n", test->name, zoom,
                    inner->x - outer->x, inner->y - outer->y, outer->w, outer->h,
                    test->left * scale, test->top * scale, test->width * scale, test->height * scale);
            ++failures;
        }
    }
    sb_view_destroy(view);
}

static void class_reflow(void) {
    const char html[] = "<style>body{margin:0}.host{width:200px}.box{--edges:10px 20px;"
        "padding-inline:var(--edges);width:20px;height:10px;background:green}"
        ".box.wide{--edges:40px 5px}.inside{width:20px;height:10px;background:red}</style>"
        "<div class=host><div id=box class=box><div id=inside class=inside></div></div></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 240));
    size_t box = node_id(view, "box"), inside = node_id(view, "inside");
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, 240 * zoom / 100));
        for (int state = 0; state < 3; ++state) {
            if (state) assert(!sb_document_update(view, box, state == 1 ? "box wide" : "box", NULL));
            const sb_command *outer = fill(view, box), *inner = fill(view, inside);
            int expected = (state == 1 ? 40 : 10) * zoom / 100;
            if (inner->x - outer->x != expected) {
                fprintf(stderr, "class zoom %d state %d: got x=%d, expected %d\n",
                        zoom, state, inner->x - outer->x, expected);
                ++failures;
            }
        }
    }
    sb_view_destroy(view);
}

int main(void) {
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) check_case(&cases[i]);
    class_reflow();
    if (failures) fprintf(stderr, "%d logical padding checks failed\n", failures);
    else puts("logical padding checks passed");
    return failures ? 1 : 0;
}
