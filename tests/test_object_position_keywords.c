#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t index_of(sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i) {
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    }
    assert(!"missing node");
    return 0;
}

static void check(const char *value, int valid, int x, int y) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>body{--pos:%s}#fixed{object-position:80%% 70%%;object-position:%s}"
        "#variable{object-position:80%% 70%%;object-position:var(--pos)}</style>"
        "<div id=fixed></div><div id=variable></div>", value, value);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 100));
    const sb_style *fixed = &view->doc.nodes[index_of(view, "fixed")].style;
    const sb_style *variable = &view->doc.nodes[index_of(view, "variable")].style;
    int fx = valid ? x * 100 : 3000;
    int fy = valid ? y * 100 : 2000;
    int vx = valid ? x * 100 : 0;
    int vy = valid ? y * 100 : 0;
    if (fixed->object_x != fx || fixed->object_y != fy || variable->object_x != vx || variable->object_y != vy)
        fprintf(stderr, "%s fixed %d/%d expected %d/%d variable %d/%d expected %d/%d\n", value,
                fixed->object_x, fixed->object_y, fx, fy, variable->object_x, variable->object_y, vx, vy);
    assert(fixed->object_x == fx && fixed->object_y == fy);
    assert(variable->object_x == vx && variable->object_y == vy);
    sb_view_destroy(view);
}

static void paint(sb_view *view, int changed, int zoom, int density) {
    int width = zoom / 2;
    int stride = width * density;
    int unit = zoom / 100 * density;
    size_t count = (size_t)stride * width * density;
    uint32_t *pixels = calloc(count, sizeof *pixels);
    assert(pixels);
    assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, width, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0, 0, width, width}, 0));
    assert(pixels[(size_t)5 * unit * stride + 4 * unit] == (changed ? 0xffffff : 0xff0000));
    assert(pixels[(size_t)15 * unit * stride + 4 * unit] == 0xff0000);
    assert(pixels[(size_t)15 * unit * stride + 15 * unit] == (changed ? 0xffff00 : 0x008000));
    free(pixels);
}

int main(void) {
    static const struct { const char *value; int x, y; } cases[] = {
        {"left", -50, 0}, {"right", 50, 0}, {"top", 0, -50}, {"bottom", 0, 50},
        {"center", 0, 0}, {"40%", -10, 0}, {"left top", -50, -50},
        {"top left", -50, -50}, {"right bottom", 50, 50}, {"bottom right", 50, 50},
        {"center left", -50, 0}, {"bottom center", 0, 50}, {"center center", 0, 0},
        {"left 25%", -50, -25}, {"25% bottom", -25, 50}, {"center 25%", 0, -25},
        {"25% center", -25, 0}, {"50% 50%", 0, 0}, {"RIGHT ToP", 50, -50},
        {"left 20% top 30%", -30, -20}, {"bottom 30% right 20%", 30, 20},
        {"right 100% bottom 0%", -50, 50}
    };
    static const char *invalid[] = {"top 25%", "25% left", "left right", "top bottom",
        "right 25% bottom", "left top 25%", "left 0% right 0%", "left 1001%",
        "left 10em", "right left 20% 30%", "garbage"};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i)
        check(cases[i].value, 1, cases[i].x, cases[i].y);
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i)
        check(invalid[i], 0, 0, 0);

    const char cascade[] = "<style>body{--x:right;--y:top}"
        "#split{object-position:var(--y) var(--x)}"
        "#fallback{object-position:var(--missing,bottom left)}"
        "#priority{object-position:var(--x) var(--y)!important;object-position:left bottom}"
        "#fixedPriority{object-position:left bottom!important;object-position:var(--x) var(--y)}"
        "#after{object-position:var(--x) var(--y);object-position:bottom left}"
        "</style><div id=split></div><div id=fallback></div><div id=priority></div>"
        "<div id=fixedPriority></div><div id=after></div>";
    sb_view *control = sb_srvrui_create(NULL);
    assert(control && !sb_view_load_html(control, cascade, strlen(cascade)) && !sb_view_layout(control, 100));
    const sb_style *s = &control->doc.nodes[index_of(control, "split")].style;
    assert(s->object_x == 5000 && s->object_y == -5000);
    s = &control->doc.nodes[index_of(control, "priority")].style;
    assert(s->object_x == 5000 && s->object_y == -5000);
    const char *left_bottom[] = {"fallback", "fixedPriority", "after"};
    for (size_t i = 0; i < sizeof left_bottom / sizeof *left_bottom; ++i) {
        s = &control->doc.nodes[index_of(control, left_bottom[i])].style;
        assert(s->object_x == -5000 && s->object_y == 5000);
    }
    sb_view_destroy(control);

    const char html[] = "<style>body{margin:0}.parent{--pos:left;--fit:cover}"
        ".changed{--pos:bottom right;--fit:contain}img{display:block;width:20px;height:20px;"
        "object-fit:var(--fit);object-position:var(--pos)}</style>"
        "<div id=parent class=parent><img id=image src=x></div>";
    const char fixed[] = "<style>body{margin:0}img{display:block;width:20px;height:20px;"
        "object-fit:cover;object-position:left}.changed img{object-fit:contain;object-position:bottom right}</style>"
        "<div id=parent class=parent><img id=image src=x></div>";
    uint32_t source[] = {0xff0000, 0x008000, 0x0000ff, 0xffff00,
                         0xff0000, 0x008000, 0x0000ff, 0xffff00};
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)));
    sb_view *fixed_view = sb_srvrui_create(NULL);
    assert(fixed_view && !sb_view_load_html(fixed_view, fixed, strlen(fixed)));
    sb_node *image = &view->doc.nodes[index_of(view, "image")];
    sb_node *fixed_image = &fixed_view->doc.nodes[index_of(fixed_view, "image")];
    image->pixels = source;
    image->image_width = 4;
    image->image_height = 2;
    fixed_image->pixels = source;
    fixed_image->image_width = 4;
    fixed_image->image_height = 2;
    size_t parent = index_of(view, "parent");
    size_t fixed_parent = index_of(fixed_view, "parent");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, parent, state == 1 ? "parent changed" : "parent", NULL));
        assert(!sb_document_update(fixed_view, fixed_parent, state == 1 ? "parent changed" : "parent", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) {
                paint(view, state == 1, zoom, density);
                paint(fixed_view, state == 1, zoom, density);
            }
    }
    sb_view_destroy(view);
    sb_view_destroy(fixed_view);
    puts("object position keywords passed");
}
