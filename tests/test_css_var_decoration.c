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

static void same(sb_view *view, const char *actual, const char *expected) {
    const sb_style *a = &view->doc.nodes[index_of(view, actual)].style;
    const sb_style *b = &view->doc.nodes[index_of(view, expected)].style;
    if (a->decoration_line != b->decoration_line || a->decoration_color != b->decoration_color)
        fprintf(stderr, "%s line/color %u/%06x vs %s %u/%06x\n", actual, a->decoration_line,
                a->decoration_color, expected, b->decoration_line, b->decoration_color);
    assert(a->decoration_line == b->decoration_line);
    assert(a->decoration_color == b->decoration_color);
}

static void compare_frames(sb_view *a, sb_view *b, int changed, int zoom, int density) {
    int width = zoom;
    int height = zoom;
    int stride = width * density;
    size_t count = (size_t)stride * height * density;
    uint32_t *left = calloc(count, sizeof *left);
    uint32_t *right = calloc(count, sizeof *right);
    assert(left && right);
    assert(!sb_view_set_zoom(a, zoom) && !sb_view_set_zoom(b, zoom));
    assert(!sb_view_layout(a, width) && !sb_view_layout(b, width));
    struct desk_canvas ca, cb;
    assert(!desk_canvas_init_scaled(&ca, left, width, height, stride, density));
    assert(!desk_canvas_init_scaled(&cb, right, width, height, stride, density));
    assert(!sb_srvrui_paint(a, &ca, (struct desk_rect){0, 0, width, height}, 0));
    assert(!sb_srvrui_paint(b, &cb, (struct desk_rect){0, 0, width, height}, 0));
    assert(!memcmp(left, right, count * sizeof *left));
    size_t red = 0, blue = 0, green = 0;
    for (size_t i = 0; i < count; ++i) {
        red += left[i] == 0xff0000;
        blue += left[i] == 0x0000ff;
        green += left[i] == 0x008000;
    }
    assert(changed ? !red && !blue && green : red && blue && !green);
    free(left);
    free(right);
}

int main(void) {
    const char html[] = "<style>body{color:blue;--line:underline overline;--color:green;--deco:underline overline green}"
        "#ref{text-decoration:underline overline green}"
        "#long{text-decoration-line:var(--line);text-decoration-color:var(--color)}"
        "#short{text-decoration:var(--deco)}#fallback{text-decoration:var(--missing,underline overline green)}"
        "#priority{text-decoration:var(--deco)!important;text-decoration:none red}"
        "#fixedPriority{text-decoration:underline overline green!important;text-decoration:var(--missing)}"
        "#after{text-decoration:var(--deco);text-decoration:underline overline green}"
        "#part{text-decoration-line:underline overline!important;text-decoration:var(--missing,none green)}"
        "#invalid{text-decoration:underline green;text-decoration:var(--missing)}"
        "#bad{text-decoration:underline green;text-decoration:var(--missing,underline none)}"
        "#badPartial{text-decoration:underline green;text-decoration:var(--missing,green underline none)}"
        "#invalidLong{text-decoration:underline green;text-decoration-line:var(--missing);text-decoration-color:var(--missing)}"
        "#malformedLong{text-decoration:underline overline green;text-decoration-line:var(nope);text-decoration-color:var(nope)}"
        "#badMerge{--prefix:re;text-decoration:underline green;text-decoration-color:var(--prefix)d}"
        "#reset{text-decoration:none currentColor}#malformed{text-decoration:underline overline green;text-decoration:var(nope)}"
        "#currentRef{text-decoration:underline currentColor}"
        "#current{text-decoration-color:green;text-decoration:var(--missing,underline)}"
        "#lineFallback{text-decoration-line:var(--missing,underline);text-decoration-color:var(--missing,currentColor)}"
        "#parent{color:red;text-decoration-line:overline;text-decoration-color:currentColor}"
        "#inherit{color:blue;text-decoration-line:var(--missing,inherit);text-decoration-color:var(--missing,inherit)}"
        "#inheritFixed{color:blue;text-decoration:inherit}"
        "#parentGreen{text-decoration-color:green;text-decoration-line:overline}"
        "#inheritGreen{color:blue;text-decoration:var(--missing,inherit)}"
        "</style><div id=ref></div><div id=long></div><div id=short></div><div id=fallback></div>"
        "<div id=priority></div><div id=fixedPriority></div><div id=after></div><div id=part></div>"
        "<div id=invalid></div><div id=bad></div><div id=badPartial></div><div id=invalidLong></div>"
        "<div id=malformedLong></div><div id=badMerge></div><div id=reset></div>"
        "<div id=malformed></div><div id=currentRef></div><div id=current></div><div id=lineFallback></div>"
        "<div id=parent><span id=inherit>word</span><span id=inheritFixed>word</span></div>"
        "<div id=parentGreen><span id=inheritGreen>word</span></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    same(view, "long", "ref");
    same(view, "short", "ref");
    same(view, "fallback", "ref");
    same(view, "priority", "ref");
    same(view, "fixedPriority", "ref");
    same(view, "after", "ref");
    same(view, "part", "ref");
    same(view, "invalid", "reset");
    same(view, "bad", "reset");
    same(view, "badPartial", "reset");
    same(view, "invalidLong", "reset");
    same(view, "malformed", "ref");
    same(view, "malformedLong", "ref");
    same(view, "badMerge", "currentRef");
    same(view, "current", "currentRef");
    same(view, "lineFallback", "currentRef");
    const sb_style *inherited = &view->doc.nodes[index_of(view, "inherit")].style;
    assert(inherited->decoration_line == SB_OVERLINE && inherited->decoration_color == 0x0000ff);
    same(view, "inheritFixed", "inherit");
    inherited = &view->doc.nodes[index_of(view, "inheritGreen")].style;
    assert(inherited->decoration_line == SB_OVERLINE && inherited->decoration_color == 0x008000);
    sb_view_destroy(view);

    const char variable[] = "<style>body{margin:0;color:blue}.parent{--deco:underline red}"
        ".changed{--deco:overline currentColor;color:green}p{margin:0;text-decoration:var(--deco)}</style>"
        "<div id=parent class=parent><p>MMMM</p></div>";
    const char reference[] = "<style>body{margin:0;color:blue}p{margin:0;text-decoration:underline red}"
        ".changed{color:green}.changed p{text-decoration:overline currentColor}</style>"
        "<div id=parent class=parent><p>MMMM</p></div>";
    sb_view *a = sb_srvrui_create(NULL);
    sb_view *b = sb_srvrui_create(NULL);
    assert(a && b && !sb_view_load_html(a, variable, strlen(variable)));
    assert(!sb_view_load_html(b, reference, strlen(reference)));
    size_t pa = index_of(a, "parent"), pb = index_of(b, "parent");
    for (int state = 0; state < 3; ++state) {
        const char *classes = state == 1 ? "parent changed" : "parent";
        assert(!sb_document_update(a, pa, classes, NULL));
        assert(!sb_document_update(b, pb, classes, NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100)
            for (int density = 1; density <= 2; ++density) compare_frames(a, b, state == 1, zoom, density);
    }
    sb_view_destroy(a);
    sb_view_destroy(b);
    puts("custom property decorations passed");
}
