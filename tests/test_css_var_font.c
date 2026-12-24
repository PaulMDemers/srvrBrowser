#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static size_t idx(sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}
static void font(sb_view *v, const char *id, int size, sb_line_kind kind, int line) {
    sb_style *s = &v->doc.nodes[idx(v, id)].style;
    if (s->font_size != size || s->line_kind != kind || s->line_height != line)
        fprintf(stderr, "%s got font=%d kind=%d line=%d expected=%d,%d,%d\n", id, s->font_size, s->line_kind,
                s->line_height, size, kind, line);
    assert(s->font_size == size && s->line_kind == kind && s->line_height == line);
}
static void paint(sb_view *v, int zoom, int wide) {
    int z = zoom / 100, w = 80 * z, h = 60 * z;
    assert(!sb_view_set_zoom(v, zoom) && !sb_view_layout(v, w));
    uint32_t *pixels = calloc((size_t)w * h, sizeof *pixels);
    assert(pixels);
    struct desk_canvas c;
    assert(!desk_canvas_init(&c, pixels, w, h, w));
    assert(!sb_srvrui_paint(v, &c, (struct desk_rect){0, 0, w, h}, 0));
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            assert(pixels[y * w + x] ==
                   (x < (wide ? 40 : 20) * z && y < (wide ? 20 : 10) * z ? 0x008000 : 0xffffff));
    free(pixels);
}
int main(void) {
    const char html[] =
        "<style>html{--root:20px;font-size:var(--root)}body{font-size:20px;line-height:1.5}"
        ".box{--f:50%;--l:150%;line-height:var(--l);font-size:var(--f);width:2em;height:1em}"
        ".wide{--f:100%}#child{font-size:20px}"
        "#invalid{font-size:10px;font-size:var(--missing);line-height:10px;line-height:var(--missing)}"
        "#initial{font-size:var(--missing,initial);line-height:var(--missing,initial)}"
        "#unitless{--l:1.5;font-size:10px;line-height:var(--l)}#unitlessChild{font-size:20px}"
        "#rem{font-size:var(--f,1.5rem);line-height:var(--l,2rem)}"
        "#priority{font-size:var(--f,30px)!important;font-size:10px;line-height:var(--l,2)!important;line-height:1}"
        "#unset{font-size:10px;font-size:var(--x,unset);line-height:10px;line-height:var(--x,unset)}"
        "#badValue{--x:red;font-size:10px;font-size:var(--x);line-height:10px;line-height:var(--x)}"
        "#malformed{font-size:10px;font-size:var(nope);line-height:10px;line-height:var(nope)}"
        "#literalWins{font-size:var(--f,30px);font-size:10px;line-height:var(--l,2);line-height:1}"
        "</style><div id=box class=box><div id=child></div></div><div id=invalid></div><div id=initial></div>"
        "<div id=unitless><div id=unitlessChild></div></div><div id=rem></div><div id=priority></div>"
        "<div id=unset></div><div id=badValue></div><div id=malformed></div><div id=literalWins></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 80));
    font(v, "box", 10, SB_LINE_LENGTH, 15000);
    font(v, "child", 20, SB_LINE_LENGTH, 15000);
    font(v, "invalid", 20, SB_LINE_NUMBER, 1500);
    font(v, "initial", 16, SB_LINE_NORMAL, 0);
    font(v, "unitless", 10, SB_LINE_NUMBER, 1500);
    font(v, "unitlessChild", 20, SB_LINE_NUMBER, 1500);
    font(v, "rem", 30, SB_LINE_LENGTH, 40000);
    font(v, "priority", 30, SB_LINE_NUMBER, 2000);
    font(v, "unset", 20, SB_LINE_NUMBER, 1500);
    font(v, "badValue", 20, SB_LINE_NUMBER, 1500);
    font(v, "malformed", 10, SB_LINE_LENGTH, 10000);
    font(v, "literalWins", 10, SB_LINE_NUMBER, 1000);
    size_t box = idx(v, "box");
    assert(!sb_document_update(v, box, "box wide", NULL));
    font(v, "box", 20, SB_LINE_LENGTH, 30000);
    font(v, "child", 20, SB_LINE_LENGTH, 30000);
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0;background:white;font-size:20px}.box{--f:50%;--l:150%;"
        "line-height:var(--l);font-size:var(--f);width:2em;height:1em;background:green}.wide{--f:100%}"
        "</style><div id=box class=box></div>";
    v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 80));
    box = idx(v, "box");
    for (int z = 100; z <= 200; z += 100)
        paint(v, z, 0);
    assert(!sb_document_update(v, box, "box wide", NULL));
    for (int z = 100; z <= 200; z += 100)
        paint(v, z, 1);
    assert(!sb_document_update(v, box, "box", NULL));
    for (int z = 100; z <= 200; z += 100)
        paint(v, z, 0);
    sb_view_destroy(v);
    puts("custom property fonts passed");
}
