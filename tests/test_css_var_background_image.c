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
    if (!strcmp(background, "white"))
        assert(actual[0] == 0xffffff);
    else
        assert(((actual[0] >> 16) & 255) > 240 && (actual[stride - 1] & 255) > 240);
    sb_view_destroy(ref);
}
int main(void) {
    const char html[] =
        "<style>body{margin:0;--bg:linear-gradient(to right,red,blue);--clip:content-box}"
        "#image{background-image:var(--bg);background-clip:var(--clip)}"
        "#invalid{background-image:linear-gradient(red,blue);background-image:var(--missing);"
        "background-clip:content-box;background-clip:var(--missing)}"
        "#before{background-image:var(--bg);background:red}#after{background:red;background-image:var(--bg)}"
        "#important{background-image:var(--bg)!important;background:red}"
        "#clipbefore{background-clip:var(--clip);background:red}#clipafter{background:red;background-clip:var(--clip)}"
        "#pendingAfter{background:var(--missing,red);background-image:var(--bg);background-clip:var(--clip)}"
        "#pendingBefore{background-image:var(--bg);background-clip:var(--clip);background:var(--missing,red)}"
        "#pendingImportant{background-image:var(--bg)!important;background-clip:var(--clip)!important;background:var(--missing,red)}"
        "#normal{background:blue;background-image:linear-gradient(red,blue);background-clip:padding-box}"
        "#normalReset{background-clip:content-box;background-clip:unset}"
        "#malformed{background-image:linear-gradient(red,blue);background-image:var(nope);"
        "background-clip:content-box;background-clip:var(nope)}"
        "#parent{background-image:linear-gradient(red,blue);background-clip:content-box}"
        "#inherit{background-image:var(--missing,inherit);background-clip:var(--missing,inherit)}"
        "#none{background-image:var(--missing,none);background-clip:var(--missing,initial)}"
        "#invalidValue{--bad:15px;background-image:linear-gradient(red,blue);background-image:var(--bad);"
        "background-clip:content-box;background-clip:var(--bad)}"
        "</style><div id=image></div><div id=invalid></div><div id=before></div><div id=after></div>"
        "<div id=important></div><div id=clipbefore></div><div id=clipafter></div><div id=normal></div>"
        "<div id=pendingAfter></div><div id=pendingBefore></div><div id=pendingImportant></div>"
        "<div id=normalReset></div><div id=malformed></div>"
        "<div id=parent><div id=inherit></div></div><div id=none></div><div id=invalidValue></div>";
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 20));
    style(v, "image", 0, 0, 2, SB_BACKGROUND_CONTENT);
    style(v, "invalid", 0, 0, 0, SB_BACKGROUND_BORDER);
    style(v, "before", 1, 0xff0000, 0, SB_BACKGROUND_BORDER);
    style(v, "after", 1, 0xff0000, 2, SB_BACKGROUND_BORDER);
    style(v, "important", 1, 0xff0000, 2, SB_BACKGROUND_BORDER);
    style(v, "clipbefore", 1, 0xff0000, 0, SB_BACKGROUND_BORDER);
    style(v, "clipafter", 1, 0xff0000, 0, SB_BACKGROUND_CONTENT);
    style(v, "normal", 1, 0x0000ff, 2, SB_BACKGROUND_PADDING);
    style(v, "pendingAfter", 1, 0xff0000, 2, SB_BACKGROUND_CONTENT);
    style(v, "pendingBefore", 1, 0xff0000, 0, SB_BACKGROUND_BORDER);
    style(v, "pendingImportant", 1, 0xff0000, 2, SB_BACKGROUND_CONTENT);
    style(v, "normalReset", 0, 0, 0, SB_BACKGROUND_BORDER);
    style(v, "malformed", 0, 0, 2, SB_BACKGROUND_CONTENT);
    style(v, "inherit", 0, 0, 2, SB_BACKGROUND_CONTENT);
    style(v, "none", 0, 0, 0, SB_BACKGROUND_BORDER);
    style(v, "invalidValue", 0, 0, 0, SB_BACKGROUND_BORDER);
    sb_view_destroy(v);
    const char page[] =
        "<style>body{margin:0;background:white}.box{--bg:linear-gradient(to right,red,blue);"
        "width:20px;height:20px;background-image:var(--bg)}.wide{--bg:none}</style><div id=box class=box></div>";
    v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, 20));
    size_t box = idx(v, "box");
    for (int d = 1; d <= 2; ++d)
        compare(v, "linear-gradient(to right,red,blue)", d);
    assert(!sb_document_update(v, box, "box wide", NULL));
    for (int d = 1; d <= 2; ++d)
        compare(v, "white", d);
    assert(!sb_document_update(v, box, "box", NULL));
    for (int d = 1; d <= 2; ++d)
        compare(v, "linear-gradient(to right,red,blue)", d);
    sb_view_destroy(v);
    puts("custom property background longhands passed");
}
