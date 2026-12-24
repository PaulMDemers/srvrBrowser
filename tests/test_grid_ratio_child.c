#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const sb_command *fill(const sb_view *view, uint32_t color) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_FILL && c->color == color) return c;
    }
    assert(!"missing grid fill");
    return NULL;
}

/* A fixed or stretched row supplies the height. In automatic columns the
 * child's preferred ratio feeds the parent's min-content contribution. */
static void check(sb_view *v, int row, int track, int width, int item, int child) {
    static const char *const rows[] = {"", "grid-template-rows:80%;", "grid-template-rows:120px;"};
    static const char *const tracks[] = {"", "grid-template-columns:auto;", "grid-template-columns:40px;",
        "grid-template-columns:min-content;", "grid-template-columns:max-content;"};
    static const char *const items[] = {
        "height:100%", "height:50%", "height:80px", "height:auto", "height:100%;min-width:0",
        "height:100%;padding:4px;border:2px solid blue;box-sizing:border-box", "height:100%;max-width:80px"
    };
    static const char *const children[] = {
        "height:100%;aspect-ratio:1", "height:50%;aspect-ratio:2", "height:40px;aspect-ratio:2"
    };
    char html[512];
    int length = snprintf(html, sizeof html,
        "<!doctype html><style>body{margin:0}</style>"
        "<div style='display:grid;width:%dpx;height:100px;justify-items:center;%s%s'>"
        "<div style='%s;background:green'> <div style='%s;background:red'></div> </div></div>",
        width, rows[row], tracks[track], items[item], children[child]);
    assert(length > 0 && (size_t)length < sizeof html);
    assert(!sb_view_load_html(v, html, (size_t)length));
    int basis = row == 0 ? 100 : row == 1 ? 80 : 120;
    int height = item == 1 ? basis / 2 : item == 2 ? 80 : basis;
    int edges = item == 5 ? 12 : 0;
    int h = child == 2 ? 40 : (height - edges) / (child + 1);
    int w = (child ? 2 : 1) * h;
    int box = item == 6 && w > 80 ? 80 : w + edges;
    int column = track == 2 ? 40 : track >= 3 ? box : width || item == 4 ? width : box;
    int x = (column - box) / 2;
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, 240 * z));
        const sb_command *a = fill(v, 0x008000), *b = fill(v, 0xff0000);
        assert(a->x == x * z && a->w == box * z && a->h == height * z);
        assert(b->x == (x + edges / 2) * z && b->w == w * z && b->h == h * z);
    }
}

/* Transfer the unrounded percentage into the intrinsic column and painted
 * width. The 12.5px source still paints as 13px at default zoom. */
static void fractional(sb_view *v, const char *container, const char *style, int width, int twice_height) {
    char html[512];
    int n = snprintf(html, sizeof html, "<!doctype html><style>body{margin:0}</style>"
        "<div style='height:25px;%s'><div style='height:50%%;aspect-ratio:2;background:red;%s'></div></div>",
        container, style);
    assert(n > 0 && (size_t)n < sizeof html);
    assert(!sb_view_load_html(v, html, (size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, 240 * z));
        const sb_command *child = fill(v, 0xff0000);
        assert(child->w == width * z && child->h == (twice_height * z + 1) / 2);
        if (strstr(container, "grid")) assert(fill(v, 0x008000)->w == width * z);
    }
}

/* The definite row supplies both aspect ratios. Contributions follow
 * order-modified placement and must not leak to the flexible sibling. */
static void adjacent_columns(sb_view *view) {
    const char html[] =
        "<style>body{margin:0}#grid{display:grid;width:292px;grid-template-rows:112px;"
        "grid-template-columns:max-content min-content 1fr;gap:8px}"
        "#first>div{height:100%;aspect-ratio:1;background:red}"
        "#second>div{height:50%;aspect-ratio:1;background:green}"
        "#grid.swap #second{order:-1}#tail{background:blue}"
        "#grid.lead{grid-template-columns:40px 132px 1fr;justify-items:center}"
        "#grid.lead #tail{order:-1;width:40px}</style>"
        "<div id=grid><div id=first><div></div></div><div style='display:none'></div>"
        "<div id=second><div></div></div><div id=tail></div></div>";
    assert(!sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    size_t grid = 1;
    while (grid < view->doc.count && (!view->doc.nodes[grid].id || strcmp(view->doc.nodes[grid].id, "grid"))) ++grid;
    assert(grid < view->doc.count);
    const char *classes[] = {"", "swap", "lead", ""};
    for (int pass = 0; pass < 4; ++pass) {
        if (pass) assert(!sb_document_update(view, grid, classes[pass], NULL));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(view, z * 100));
            const sb_command *a = fill(view, 0xff0000), *b = fill(view, 0x008000), *tail = fill(view, 0x0000ff);
            if (pass == 2) {
                assert(tail->x == 0 && tail->w == 40 * z);
                assert(a->x == 58 * z && a->w == 112 * z);
                assert(b->x == 212 * z && b->w == 56 * z);
                continue;
            }
            assert(a->w == 112 * z && a->h == a->w && a->x == (pass == 1 ? 64 : 0) * z);
            assert(b->w == 56 * z && b->h == b->w && b->x == (pass == 1 ? 0 : 120) * z);
            assert(tail->x == 184 * z && tail->w == 108 * z);
        }
    }
}

int main(void) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view);
    for (int track = 0; track < 5; ++track)
        for (int width = 0; width <= 180; width += 180)
            for (int item = 0; item < 7; ++item)
                for (int child = 0; child < 3; ++child)
                    for (int row = 0; row < 3; ++row) check(view, row, track, width, item, child);
    fractional(view, "display:inline-grid;grid-template-columns:max-content;grid-template-rows:25px;background:green", "", 25, 25);
    fractional(view, "display:flex", "", 25, 25);
    fractional(view, "", "height:calc(50% + 1px)", 27, 27);
    fractional(view, "", "box-sizing:border-box;padding:1px", 25, 25);
    fractional(view, "", "box-sizing:border-box;padding:1px;aspect-ratio:auto 2", 23, 25);
    fractional(view, "", "max-height:10px", 20, 20);
    fractional(view, "", "max-height:10px;min-height:15px", 30, 30);
    adjacent_columns(view);
    sb_view_destroy(view);
    puts("630 grid ratio geometries matched at both zooms");
    return 0;
}
