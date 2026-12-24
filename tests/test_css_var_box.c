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
    if (a->float_side != b->float_side || a->clear_side != b->clear_side ||
        a->border_box != b->border_box || a->clip_overflow != b->clip_overflow)
        fprintf(stderr, "%s differs from %s\n", actual, expected);
    assert(a->overflow_clip_only == b->overflow_clip_only);
    assert(a->float_side == b->float_side && a->clear_side == b->clear_side);
    assert(a->border_box == b->border_box && a->clip_overflow == b->clip_overflow);
}

static const sb_command *fill(sb_view *view, const char *id) {
    size_t node = index_of(view, id);
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_FILL && c->node == node) return c;
    }
    assert(!"missing fill");
    return NULL;
}

static void compare_frames(sb_view *a, sb_view *b, int changed, int zoom, int density) {
    int width = zoom;
    int height = zoom;
    int stride = width * density;
    int scale = zoom / 100;
    size_t bytes = (size_t)stride * height * density * sizeof(uint32_t);
    uint32_t *left = calloc(1, bytes);
    uint32_t *right = calloc(1, bytes);
    assert(left && right);
    assert(!sb_view_set_zoom(a, zoom) && !sb_view_set_zoom(b, zoom));
    assert(!sb_view_layout(a, width) && !sb_view_layout(b, width));
    const sb_command *box = fill(a, "box");
    const sb_command *next = fill(a, "next");
    assert(box->w == (changed ? 40 : 50) * scale);
    assert(box->h == (changed ? 20 : 30) * scale);
    assert(next->y == (changed ? 20 : 30) * scale);
    struct desk_canvas ca, cb;
    assert(!desk_canvas_init_scaled(&ca, left, width, height, stride, density));
    assert(!desk_canvas_init_scaled(&cb, right, width, height, stride, density));
    assert(!sb_srvrui_paint(a, &ca, (struct desk_rect){0, 0, width, height}, 0));
    assert(!sb_srvrui_paint(b, &cb, (struct desk_rect){0, 0, width, height}, 0));
    assert(!memcmp(left, right, bytes));
    size_t sample = (size_t)(10 * scale * density) * stride + 55 * scale * density;
    assert(left[sample] == (changed ? 0xffffff : 0x0000ff));
    free(left);
    free(right);
}

int main(void) {
    const char html[] = "<style>body{--f:left;--c:both;--b:border-box;--o:hidden}"
        "#ref{float:left;clear:both;box-sizing:border-box;overflow:hidden}"
        "#var{float:var(--f);clear:var(--c);box-sizing:var(--b);overflow:var(--o)}"
        "#fallback{float:var(--missing,left);clear:var(--missing,both);"
        "box-sizing:var(--missing,border-box);overflow:var(--missing,hidden)}"
        "#invalid{float:left;float:var(--missing);clear:both;clear:var(--missing);"
        "box-sizing:border-box;box-sizing:var(--missing);overflow:hidden;overflow:var(--missing)}"
        "#clip{overflow:var(--missing,clip)}#clipRef{overflow:clip}"
        "#initialRef{float:none;clear:none;box-sizing:content-box;overflow:visible}"
        "#initial{float:var(--missing,initial);clear:var(--missing,unset);"
        "box-sizing:var(--missing,initial);overflow:var(--missing,unset)}"
        "#priority{float:var(--f)!important;float:none;clear:var(--c)!important;clear:none;"
        "box-sizing:var(--b)!important;box-sizing:content-box;overflow:var(--o)!important;overflow:visible}"
        "#after{float:var(--f);float:none;clear:var(--c);clear:none;"
        "box-sizing:var(--b);box-sizing:content-box;overflow:var(--o);overflow:visible}"
        "#malformed{float:left;float:var(nope);clear:both;clear:var(nope);"
        "box-sizing:border-box;box-sizing:var(nope);overflow:hidden;overflow:var(nope)}"
        "#parent{float:left;clear:both;box-sizing:border-box;overflow:hidden}"
        "#inherit{float:var(--missing,inherit);clear:var(--missing,inherit);"
        "box-sizing:var(--missing,inherit);overflow:var(--missing,inherit)}"
        "#invalidChild{float:var(--missing);clear:var(--missing);box-sizing:var(--missing);overflow:var(--missing)}"
        "#invalidValues{float:var(--missing,both);clear:var(--missing,red);"
        "box-sizing:var(--missing,red);overflow:var(--missing,hidden visible)}"
        "</style><div id=ref></div><div id=var></div><div id=fallback></div><div id=invalid></div>"
        "<div id=clip></div><div id=clipRef></div><div id=initialRef></div><div id=initial></div><div id=priority></div><div id=after></div>"
        "<div id=malformed></div><div id=parent><div id=inherit></div><div id=invalidChild></div>"
        "<div id=invalidValues></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    same_style(view, "var", "ref");
    same_style(view, "clip", "clipRef");
    assert(view->doc.nodes[index_of(view, "clip")].style.overflow_clip_only);
    same_style(view, "fallback", "ref");
    same_style(view, "invalid", "initialRef");
    same_style(view, "initial", "initialRef");
    same_style(view, "priority", "ref");
    same_style(view, "after", "initialRef");
    same_style(view, "malformed", "ref");
    same_style(view, "inherit", "ref");
    same_style(view, "invalidChild", "initialRef");
    same_style(view, "invalidValues", "initialRef");
    sb_view_destroy(view);

    const char variable[] = "<style>body{margin:0}.parent{width:100px;--f:none;--c:none;--b:content-box;--o:visible}"
        ".changed{--f:left;--c:both;--b:border-box;--o:hidden}"
        ".box{float:var(--f);box-sizing:var(--b);overflow:var(--o);width:40px;height:20px;padding:5px;background:red}"
        ".child{width:60px;height:30px;background:blue}.next{clear:var(--c);width:10px;height:10px;background:green}</style>"
        "<div id=parent class=parent><div id=box class=box><div class=child></div></div><div id=next class=next></div></div>";
    const char reference[] = "<style>body{margin:0}.parent{width:100px}"
        ".box{float:none;box-sizing:content-box;overflow:visible;width:40px;height:20px;padding:5px;background:red}"
        ".next{clear:none;width:10px;height:10px;background:green}.child{width:60px;height:30px;background:blue}"
        ".changed .box{float:left;box-sizing:border-box;overflow:hidden}.changed .next{clear:both}</style>"
        "<div id=parent class=parent><div id=box class=box><div class=child></div></div><div id=next class=next></div></div>";
    sb_view *a = sb_srvrui_create(NULL);
    sb_view *b = sb_srvrui_create(NULL);
    assert(a && b && !sb_view_load_html(a, variable, strlen(variable)));
    assert(!sb_view_load_html(b, reference, strlen(reference)));
    for (int state = 0; state < 3; ++state) {
        const char *classes = state == 1 ? "parent changed" : "parent";
        assert(!sb_document_update(a, index_of(a, "parent"), classes, NULL));
        assert(!sb_document_update(b, index_of(b, "parent"), classes, NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) compare_frames(a, b, state == 1, zoom, density);
    }
    sb_view_destroy(a);
    sb_view_destroy(b);
    puts("custom property box styles passed");
}
