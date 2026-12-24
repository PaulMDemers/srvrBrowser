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

static void same_style(sb_view *view, const char *actual, const char *expected) {
    const sb_style *a = &view->doc.nodes[index_of(view, actual)].style;
    const sb_style *b = &view->doc.nodes[index_of(view, expected)].style;
    if (a->object_fit != b->object_fit || a->object_x != b->object_x || a->object_y != b->object_y)
        fprintf(stderr, "%s: %d %d %d, expected %d %d %d\n", actual,
                a->object_fit, a->object_x, a->object_y, b->object_fit, b->object_x, b->object_y);
    assert(a->object_fit == b->object_fit);
    assert(a->object_x == b->object_x && a->object_y == b->object_y);
}

static void compare_frames(sb_view *a, sb_view *b, int changed, int zoom, int density) {
    int width = zoom / 2;
    int height = zoom / 2;
    int scale = zoom / 100;
    int stride = width * density;
    size_t bytes = (size_t)stride * height * density * sizeof(uint32_t);
    uint32_t *left = calloc(1, bytes);
    uint32_t *right = calloc(1, bytes);
    assert(left && right);
    assert(!sb_view_set_zoom(a, zoom) && !sb_view_set_zoom(b, zoom));
    assert(!sb_view_layout(a, width) && !sb_view_layout(b, width));
    struct desk_canvas ca, cb;
    assert(!desk_canvas_init_scaled(&ca, left, width, height, stride, density));
    assert(!desk_canvas_init_scaled(&cb, right, width, height, stride, density));
    assert(!sb_srvrui_paint(a, &ca, (struct desk_rect){0, 0, width, height}, 0));
    assert(!sb_srvrui_paint(b, &cb, (struct desk_rect){0, 0, width, height}, 0));
    assert(!memcmp(left, right, bytes));
    int unit = scale * density;
    assert(left[(size_t)5 * unit * stride + 4 * unit] == (changed ? 0xffffff : 0xff0000));
    assert(left[(size_t)15 * unit * stride + 4 * unit] == 0xff0000);
    assert(left[(size_t)15 * unit * stride + 15 * unit] == (changed ? 0xffff00 : 0x008000));
    free(left);
    free(right);
}

int main(void) {
    const char html[] = "<style>body{--fit:cover;--pos:0% 100%}"
        "#ref{object-fit:cover;object-position:0% 100%}"
        "#var{object-fit:var(--fit);object-position:var(--pos)}"
        "#split{object-fit:var(--missing,cover);object-position:var(--x,0%) var(--y,100%)}"
        "#invalid{object-fit:cover;object-fit:var(--missing);object-position:0% 100%;object-position:var(--missing)}"
        "#initialRef{object-fit:fill;object-position:center}"
        "#initial{object-fit:var(--missing,initial);object-position:var(--missing,unset)}"
        "#priority{object-fit:var(--fit)!important;object-fit:fill;object-position:var(--pos)!important;object-position:center}"
        "#fixedPriority{object-fit:cover!important;object-fit:var(--missing);"
        "object-position:0% 100%!important;object-position:var(--missing)}"
        "#after{object-fit:var(--fit);object-fit:fill;object-position:var(--pos);object-position:center}"
        "#center{object-fit:var(--missing,fill);object-position:var(--missing,center)}"
        "#wide{object-fit:var(--missing,unset);object-position:var(--missing,initial)}"
        "#malformed{object-fit:cover;object-fit:var(nope);object-position:0% 100%;object-position:var(nope)}"
        "#parent{object-fit:cover;object-position:0% 100%}"
        "#inherit{object-fit:var(--missing,inherit);object-position:var(--missing,inherit)}"
        "#bad{object-fit:var(--missing,invalid);object-position:var(--missing,1001% 50%)}"
        "</style><div id=ref></div><div id=var></div><div id=split></div><div id=invalid></div>"
        "<div id=initialRef></div><div id=initial></div><div id=priority></div><div id=fixedPriority></div>"
        "<div id=after></div><div id=center></div><div id=wide></div>"
        "<div id=malformed></div><div id=parent><div id=inherit></div><div id=bad></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    same_style(view, "var", "ref");
    same_style(view, "split", "ref");
    same_style(view, "invalid", "initialRef");
    same_style(view, "initial", "initialRef");
    same_style(view, "priority", "ref");
    same_style(view, "fixedPriority", "ref");
    same_style(view, "after", "initialRef");
    same_style(view, "center", "initialRef");
    same_style(view, "wide", "initialRef");
    same_style(view, "malformed", "ref");
    same_style(view, "inherit", "ref");
    same_style(view, "bad", "initialRef");
    sb_view_destroy(view);

    const char variable[] = "<style>body{margin:0}.parent{--fit:cover;--pos:0% 50%}"
        ".changed{--fit:contain;--pos:100% 100%}img{display:block;width:20px;height:20px;"
        "object-fit:var(--fit);object-position:var(--pos)}</style>"
        "<div id=parent class=parent><img id=image src=x></div>";
    const char reference[] = "<style>body{margin:0}img{display:block;width:20px;height:20px;"
        "object-fit:cover;object-position:0% 50%}.changed img{object-fit:contain;object-position:100% 100%}</style>"
        "<div id=parent class=parent><img id=image src=x></div>";
    uint32_t source[] = {0xff0000, 0x008000, 0x0000ff, 0xffff00,
                         0xff0000, 0x008000, 0x0000ff, 0xffff00};
    sb_view *a = sb_srvrui_create(NULL);
    sb_view *b = sb_srvrui_create(NULL);
    assert(a && b && !sb_view_load_html(a, variable, strlen(variable)));
    assert(!sb_view_load_html(b, reference, strlen(reference)));
    sb_node *ia = &a->doc.nodes[index_of(a, "image")];
    sb_node *ib = &b->doc.nodes[index_of(b, "image")];
    ia->pixels = ib->pixels = source;
    ia->image_width = ib->image_width = 4;
    ia->image_height = ib->image_height = 2;
    for (int state = 0; state < 3; ++state) {
        const char *classes = state == 1 ? "parent changed" : "parent";
        assert(!sb_document_update(a, index_of(a, "parent"), classes, NULL));
        assert(!sb_document_update(b, index_of(b, "parent"), classes, NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) compare_frames(a, b, state == 1, zoom, density);
    }
    sb_view_destroy(a);
    sb_view_destroy(b);
    puts("custom property object styles passed");
}
