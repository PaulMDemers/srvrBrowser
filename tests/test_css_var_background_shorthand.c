#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static size_t idx(sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"missing node");
    return 0;
}
static void style(sb_view *v, const char *id, int present, uint32_t rgb, int gradient,
                  sb_background_clip clip) {
    sb_style *s = &v->doc.nodes[idx(v, id)].style;
    if (s->has_background != present || (present && s->background != rgb) || s->gradient.count != gradient ||
        s->background_clip != clip)
        fprintf(stderr, "%s: has=%d color=%06x gradient=%d clip=%d expected=%d/%06x/%d/%d\n", id,
                s->has_background, s->background, s->gradient.count, s->background_clip, present, rgb,
                gradient, clip);
    assert(s->has_background == present && (!present || s->background == rgb) &&
           s->gradient.count == gradient && s->background_clip == clip);
}
static void compare(sb_view *v, const char *background, int density) {
    char html[512];
    int n = snprintf(
        html, sizeof html,
        "<style>body{margin:0;background:white}.box{width:20px;height:20px;background:%s}</style><div class=box></div>",
        background);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *ref = sb_srvrui_create(NULL);
    assert(ref && !sb_view_load_html(ref, html, strlen(html)) && !sb_view_layout(ref, 20));
    uint32_t actual[1600] = {0}, expected[1600] = {0};
    struct desk_canvas a, b;
    int stride = 20 * density;
    assert(!desk_canvas_init_scaled(&a, actual, 20, 20, stride, density) &&
           !desk_canvas_init_scaled(&b, expected, 20, 20, stride, density));
    assert(!sb_srvrui_paint(v, &a, (struct desk_rect){0, 0, 20, 20}, 0) &&
           !sb_srvrui_paint(ref, &b, (struct desk_rect){0, 0, 20, 20}, 0));
    assert(!memcmp(actual, expected, (size_t)stride * stride * sizeof *actual));
    if (!strcmp(background, "red"))
        assert(actual[0] == 0xff0000);
    else
        assert(((actual[0] >> 16) & 255) > 240 && (actual[stride - 1] & 255) > 240);
    sb_view_destroy(ref);
}
int main(void) {
    const char html[] =
        "<style>body{margin:0;--theme:red}.base{background:var(--theme)}"
        "#invalid{background:red;background-image:linear-gradient(red,blue);background-clip:content-box;background:var(--missing)}"
        "#before{background-color:blue;background:var(--theme)}#after{background:var(--theme);background-color:blue}"
        "#important{background:var(--theme)!important;background-color:blue}"
        "#imgimportant{background-image:linear-gradient(red,blue)!important;background:var(--theme)}"
        "#clipimportant{background-clip:content-box!important;background:var(--theme)}"
        "#gradient{--theme:linear-gradient(to right,red,blue);background:var(--theme)}"
        "#nested{--one:red;--two:blue;--bg:linear-gradient(to right,var(--one),var(--two));background:var(--bg)}"
        "#badValue{--bg:15px;background:red;background-image:linear-gradient(red,blue);"
        "background-clip:content-box;background:var(--bg)}"
        "#gradientImportant{--bg:linear-gradient(red,blue);background:var(--bg)!important;background-image:none}"
        "#gradientAfter{background:var(--theme);background-image:linear-gradient(red,blue)}"
        "#gradientThenColor{--bg:linear-gradient(red,blue);background:var(--bg);background-color:blue}"
        "#clipAfter{background:var(--theme);background-clip:content-box}"
        "#imageNone{--bg:linear-gradient(red,blue);background:var(--bg);background-image:none}"
        "#current{color:green;--bg:currentColor;background:var(--bg)}"
        "#malformed{background:blue;background:var(nope)}"
        "#parent{background:red;background-image:linear-gradient(red,blue);background-clip:content-box}"
        "#inherit{background:var(--missing,inherit)}"
        "</style><div id=base class=base></div><div id=invalid></div><div id=before></div><div id=after></div>"
        "<div id=important></div><div id=imgimportant></div><div id=clipimportant></div><div id=gradient></div>"
        "<div id=malformed></div><div id=nested></div><div id=badValue></div><div id=gradientImportant></div>"
        "<div id=gradientAfter></div><div id=gradientThenColor></div><div id=current></div>"
        "<div id=clipAfter></div><div id=imageNone></div>"
        "<div id=parent><div id=inherit></div></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
    style(v, "base", 1, 0xff0000, 0, SB_BACKGROUND_BORDER);
    style(v, "invalid", 0, 0, 0, SB_BACKGROUND_BORDER);
    style(v, "before", 1, 0xff0000, 0, SB_BACKGROUND_BORDER);
    style(v, "after", 1, 0x0000ff, 0, SB_BACKGROUND_BORDER);
    style(v, "important", 1, 0xff0000, 0, SB_BACKGROUND_BORDER);
    style(v, "imgimportant", 1, 0xff0000, 2, SB_BACKGROUND_BORDER);
    style(v, "clipimportant", 1, 0xff0000, 0, SB_BACKGROUND_CONTENT);
    style(v, "gradient", 0, 0, 2, SB_BACKGROUND_BORDER);
    style(v, "malformed", 1, 0x0000ff, 0, SB_BACKGROUND_BORDER);
    style(v, "inherit", 1, 0xff0000, 2, SB_BACKGROUND_CONTENT);
    style(v, "nested", 0, 0, 2, SB_BACKGROUND_BORDER);
    style(v, "badValue", 0, 0, 0, SB_BACKGROUND_BORDER);
    style(v, "gradientImportant", 0, 0, 2, SB_BACKGROUND_BORDER);
    style(v, "gradientAfter", 1, 0xff0000, 2, SB_BACKGROUND_BORDER);
    style(v, "gradientThenColor", 1, 0x0000ff, 2, SB_BACKGROUND_BORDER);
    style(v, "current", 1, 0x008000, 0, SB_BACKGROUND_BORDER);
    style(v, "clipAfter", 1, 0xff0000, 0, SB_BACKGROUND_CONTENT);
    style(v, "imageNone", 0, 0, 0, SB_BACKGROUND_BORDER);
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0;background:white;--theme:red}.box{width:20px;height:20px;background:var(--theme)}"
        ".wide{--theme:linear-gradient(to right,red,blue)}</style><div id=box class=box></div>";
    v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 20));
    size_t box = idx(v, "box");
    for (int d = 1; d <= 2; ++d)
        compare(v, "red", d);
    assert(!sb_document_update(v, box, "box wide", NULL));
    for (int d = 1; d <= 2; ++d)
        compare(v, "linear-gradient(to right,red,blue)", d);
    assert(!sb_document_update(v, box, "box", NULL));
    for (int d = 1; d <= 2; ++d)
        compare(v, "red", d);
    sb_view_destroy(v);
    puts("custom property background shorthand passed");
}
