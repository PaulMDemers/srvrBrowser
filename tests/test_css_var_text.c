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
    assert(a->pre == b->pre && a->nowrap == b->nowrap && a->pre_line == b->pre_line);
    assert(a->overflow_wrap == b->overflow_wrap);
    assert(a->text_align == b->text_align && a->text_align_last == b->text_align_last);
}

static void compare_frames(sb_view *a, sb_view *b, int zoom, int density) {
    int width = zoom;
    int height = zoom;
    int stride = width * density;
    size_t bytes = (size_t)stride * height * density * sizeof(uint32_t);
    uint32_t *left = calloc(1, bytes);
    uint32_t *right = calloc(1, bytes);
    assert(left && right);
    assert(!sb_view_set_zoom(a, zoom) && !sb_view_set_zoom(b, zoom));
    assert(!sb_view_layout(a, width) && !sb_view_layout(b, width));
    assert(sb_view_height(a) == sb_view_height(b));
    struct desk_canvas ca, cb;
    assert(!desk_canvas_init_scaled(&ca, left, width, height, stride, density));
    assert(!desk_canvas_init_scaled(&cb, right, width, height, stride, density));
    assert(!sb_srvrui_paint(a, &ca, (struct desk_rect){0, 0, width, height}, 0));
    assert(!sb_srvrui_paint(b, &cb, (struct desk_rect){0, 0, width, height}, 0));
    assert(!memcmp(left, right, bytes));
    free(left);
    free(right);
}

int main(void) {
    const char html[] = "<style>body{--w:pre-line;--o:anywhere;--a:right;--l:center;"
        "white-space:pre-line;overflow-wrap:anywhere;text-align:right;text-align-last:center}"
        "#ref{white-space:pre-line;overflow-wrap:anywhere;text-align:right;text-align-last:center}"
        "#var{white-space:var(--w);overflow-wrap:var(--o);text-align:var(--a);text-align-last:var(--l)}"
        "#invalid{white-space:normal;white-space:var(--missing);overflow-wrap:normal;overflow-wrap:var(--missing);"
        "text-align:left;text-align:var(--missing);text-align-last:left;text-align-last:var(--missing)}"
        "#fallback{white-space:var(--missing,pre-line);overflow-wrap:var(--missing,anywhere);"
        "text-align:var(--missing,right);text-align-last:var(--missing,center)}"
        "#unset{white-space:var(--missing,unset);overflow-wrap:var(--missing,unset);"
        "text-align:var(--missing,unset);text-align-last:var(--missing,unset)}"
        "#initial{white-space:var(--missing,initial);overflow-wrap:var(--missing,initial);"
        "text-align:var(--missing,initial);text-align-last:var(--missing,initial)}"
        "#initialRef{white-space:normal;overflow-wrap:normal;text-align:left;text-align-last:auto}"
        "#priority{white-space:var(--w)!important;white-space:normal;overflow-wrap:var(--o)!important;overflow-wrap:normal;"
        "text-align:var(--a)!important;text-align:left;text-align-last:var(--l)!important;text-align-last:left}"
        "#after{white-space:var(--w);white-space:normal;overflow-wrap:var(--o);overflow-wrap:normal;"
        "text-align:var(--a);text-align:left;text-align-last:var(--l);text-align-last:auto}"
        "#resetRef{text-align-last:center;text-align:right}"
        "#resetVar{text-align-last:center;text-align:var(--a)}"
        "#retainRef{text-align:right;text-align-last:center!important;text-align:left}"
        "#retainVar{text-align:right;text-align-last:center!important;text-align:var(--missing,left)}"
        "#invalidRef{text-align:inherit}#invalidVar{text-align:left;text-align:var(--missing)}"
        "#malformed{white-space:pre-line;white-space:var(nope);overflow-wrap:anywhere;overflow-wrap:var(nope);"
        "text-align:right;text-align:var(nope);text-align-last:center;text-align-last:var(nope)}"
        "</style><div id=ref></div><div id=var><span id=child></span></div><div id=invalid></div>"
        "<div id=fallback></div><div id=unset></div><div id=initial></div><div id=initialRef></div>"
        "<div id=priority></div><div id=after></div><div id=resetRef></div><div id=resetVar></div>"
        "<div id=retainRef></div><div id=retainVar></div><div id=invalidRef></div><div id=invalidVar></div>"
        "<div id=malformed></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    same_style(view, "var", "ref");
    same_style(view, "child", "ref");
    same_style(view, "invalid", "ref");
    same_style(view, "fallback", "ref");
    same_style(view, "unset", "ref");
    same_style(view, "initial", "initialRef");
    same_style(view, "priority", "ref");
    same_style(view, "after", "initialRef");
    same_style(view, "resetVar", "resetRef");
    same_style(view, "retainVar", "retainRef");
    same_style(view, "invalidVar", "invalidRef");
    same_style(view, "malformed", "ref");
    sb_view_destroy(view);

    const char variable[] = "<style>body{margin:0}.parent{--w:normal;--o:normal;--a:left;--l:auto;"
        "white-space:var(--w);overflow-wrap:var(--o);text-align:var(--a);text-align-last:var(--l)}"
        ".changed{--w:pre-line;--o:anywhere;--a:right;--l:center}p{margin:0;width:40px;line-height:16px}</style>"
        "<div id=parent class=parent><p>abcdefghij<br>xy</p></div>";
    const char reference[] = "<style>body{margin:0}.parent{white-space:normal;overflow-wrap:normal;"
        "text-align:left;text-align-last:auto}.changed{white-space:pre-line;overflow-wrap:anywhere;"
        "text-align:right;text-align-last:center}p{margin:0;width:40px;line-height:16px}</style>"
        "<div id=parent class=parent><p>abcdefghij<br>xy</p></div>";
    sb_view *a = sb_srvrui_create(NULL);
    sb_view *b = sb_srvrui_create(NULL);
    assert(a && b && !sb_view_load_html(a, variable, strlen(variable)));
    assert(!sb_view_load_html(b, reference, strlen(reference)));
    for (int state = 0; state < 3; ++state) {
        const char *classes = state == 1 ? "parent changed" : "parent";
        assert(!sb_document_update(a, index_of(a, "parent"), classes, NULL));
        assert(!sb_document_update(b, index_of(b, "parent"), classes, NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) compare_frames(a, b, zoom, density);
    }
    sb_view_destroy(a);
    sb_view_destroy(b);
    puts("custom property text styles passed");
}
