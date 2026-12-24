#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t node_id(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return i;
    assert(!"missing node");
    return 0;
}

static void basic(void) {
    const char html[] = "<style>"
        "@layer first, second;"
        "@layer second { .target { color: blue; --c:blue } }"
        "@layer first { #normal { color:red; --c:red } }"
        "@layer first { .target { background:var(--c); } }"
        "</style><div id=normal class=target></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    const sb_style *style = &view->doc.nodes[node_id(view, "normal")].style;
    assert(style->color == 0x0000ff && style->background == 0x0000ff);
    sb_view_destroy(view);
}

typedef struct {
    const char *css, *inline_css;
    unsigned color;
} layer_case;

/* The D4 important-order control mirrors WPT css/css-cascade/layer-important.html. */
static const layer_case cases[] = {
    {"@layer a,b; @layer b {.x{color:blue}} @layer a {#box{color:red}}", "", 0x0000ff},
    {"@layer a,b; @layer b {.x{color:red!important}} @layer a {.x{color:green!important}} .x{color:red!important}", "", 0x008000},
    {"@layer a {.x{color:red}} .x{color:green}", "", 0x008000},
    {".x{color:red!important} @layer a {.x{color:green!important}}", "", 0x008000},
    {"@layer a {.x{color:red!important}}", "color:green!important", 0x008000},
    {"@layer a {.x{color:red!important}}", "color:green", 0xff0000},
    {"@layer a {.x{color:red}}", "color:green", 0x008000},
    {"@layer a {.x{color:red} #box{color:green} .x{color:blue}}", "", 0x008000},
    {"@layer a {.x{color:red}} @layer a {.x{color:green}}", "", 0x008000},
    {"@layer a,b; @layer b {.x{--x:blue!important}} @layer a {.x{--x:green!important}} .x{--x:red!important;color:var(--x)}", "", 0x008000},
    {"@layer a {.x{--x:red}} .x{--x:green;color:var(--x)}", "--x:blue", 0x0000ff},
    {"@layer A,a; @layer A{.x{color:red}} @layer a{.x{color:green}}", "", 0x008000},
    {"@layer a,b; @layer b{.x{color:green}} @layer a{.x{color:red}}", "", 0x008000},
    {"@layer b,; @layer a{.x{color:red}} @layer b{.x{color:green}}", "", 0x008000},
    {"@layer a { @media (width >= 100px) {.x{color:green}} }", "", 0x008000},
    {"@supports (display:grid) { @layer a {.x{color:green}} }", "", 0x008000},
    {"body{--x:green} @layer a{.x{color:var(--x)}}", "", 0x008000},
    {"@layer a,b; @layer b{.x{color:red}} @layer \\62 {.x{color:green}}", "", 0x008000},
    {"@layer revert; @layer a{.x{color:red}} @layer revert{.x{color:green}}", "", 0xff0000},
};

static void matrix(void) {
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[2048];
        int n = snprintf(html, sizeof html, "<style>%s</style><div id=box class=x style='%s'></div>",
                         cases[i].css, cases[i].inline_css);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 200));
        unsigned got = view->doc.nodes[node_id(view, "box")].style.color;
        if (got != cases[i].color) fprintf(stderr, "layer case %zu got %06x expected %06x\n", i, got, cases[i].color);
        assert(got == cases[i].color);
        sb_view_destroy(view);
    }
}

static void cross_sheet_and_media(void) {
    const char html[] = "<style>@media (width >= 120px){@layer early{}}"
        "@layer late,early; @layer late{.x{--c:blue}}</style>"
        "<style>@layer early{.x{--c:red;color:var(--c);background:var(--c);width:20px;height:20px}}"
        "body{margin:0}a{display:block}</style><a id=box class=x href='#go'>Go</a>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t box = node_id(view, "box");
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        int scale = zoom / 100;
        assert(!sb_view_set_zoom(view, zoom));
        for (int width = 100; width <= 150; width += 50) {
            assert(!sb_view_layout(view, width * scale));
            const sb_style *style = &view->doc.nodes[box].style;
            unsigned expected = width == 100 ? 0xff0000 : 0x0000ff;
            assert(style->color == expected && style->background == expected);
            const sb_command *fill = NULL;
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].op == SB_FILL && view->layout.commands[i].node == box)
                    fill = &view->layout.commands[i];
            assert(fill && fill->w == 20 * scale && fill->h == 20 * scale);
            assert(sb_view_target_at(view, fill->x + scale, fill->y + scale) == box);
            for (int density = 1; density <= 2; ++density) {
                int pixel_width = width * scale, height = 40 * scale, stride = pixel_width * density;
                uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
                assert(pixels);
                struct desk_canvas canvas;
                assert(!desk_canvas_init_scaled(&canvas, pixels, pixel_width, height, stride, density));
                assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,pixel_width,height}, 0));
                assert(pixels[(size_t)(fill->y + 2 * scale) * density * stride +
                              (fill->x + 18 * scale) * density] == expected);
                free(pixels);
            }
        }
    }
    sb_view_destroy(view);
}

static void limits(void) {
    char html[4096];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>@layer ");
    for (int i = 0; i < 65; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "%sl%d", i ? "," : "", i);
    used += (size_t)snprintf(html + used, sizeof html - used, ";</style><div></div>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && sb_view_load_html(view, html, used) == -1);
    assert(sb_view_error(view) && strstr(sb_view_error(view), "layer limit"));
    sb_view_destroy(view);

    const char responsive[] = "<style>@layer a,b; @layer a{#box{width:20px}}"
        "@media(width >= 120px){@layer b{#box{width:40px}}}</style><div id=box></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, responsive, strlen(responsive)) && !sb_view_layout(view, 100));
    size_t box = node_id(view, "box");
    const sb_command *old = view->layout.commands;
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_layout(view, 150) == -1 && view->layout.commands == old);
    assert(view->doc.nodes[box].style.width == 20);
    view->style_budget = NULL;
    assert(!sb_view_layout(view, 150) && view->doc.nodes[box].style.width == 40);
    sb_view_destroy(view);
}

int main(void) {
    basic();
    matrix();
    cross_sheet_and_media();
    limits();
    puts("CSS layer checks passed");
    return 0;
}
