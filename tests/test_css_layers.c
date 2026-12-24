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

/* Case 1 adapts D4 from WPT layer-important.html at commit
 * 146d8da75992b51c71af28aedcd679e6bb26761c:
 * https://github.com/web-platform-tests/wpt/blob/146d8da75992b51c71af28aedcd679e6bb26761c/css/css-cascade/layer-important.html
 * This native test transcribes the CSS and expected color; it does not run
 * the upstream JavaScript harness. Case 33 similarly adapts E5 from
 * https://github.com/web-platform-tests/wpt/blob/146d8da75992b51c71af28aedcd679e6bb26761c/css/css-cascade/layer-basic.html
 * Cases 36 and 42 adapt A4 and A6 from the same upstream file. */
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
    {"@layer outer.inner{.x{color:green}}", "", 0x008000},
    {"@layer outer { @layer inner{.x{color:green}} }", "", 0x008000},
    {"@layer outer { @layer inner{#box{color:red}} .x{color:green} }", "", 0x008000},
    {"@layer outer { .x{color:red!important} @layer inner{.x{color:green!important}} }", "", 0x008000},
    {"@layer a,b; @layer a { @layer z{.x{color:red}} } @layer b { @layer x{.x{color:green}} }", "", 0x008000},
    {"@layer a.x,a.y; @layer a.y{.x{color:green}} @layer a.x{#box{color:red}}", "", 0x008000},
    {"@layer a { @layer x,y; @layer y{.x{color:green}} @layer x{#box{color:red}} }", "", 0x008000},
    {"@layer a.x{.x{--c:red!important}} @layer a.y{.x{--c:blue!important}} @layer a{.x{--c:green!important;color:var(--c)}}", "", 0xff0000},
    {"@layer a.x{.x{color:red}} @layer a { @layer x{.x{color:green}} }", "", 0x008000},
    {"@layer a .b{.x{color:red}} .x{color:green}", "", 0x008000},
    {"@layer a. b{.x{color:red}} .x{color:green}", "", 0x008000},
    {"@layer a/**/.b{.x{color:green}}", "", 0x008000},
    {"@layer default {.x{color:green}}", "", 0x008000},
    {"@layer a.default {.x{color:green}}", "", 0x008000},
    {"@layer A.B,B,A.A; @layer A{@layer A{.x{color:red}} @layer B{.x{color:red}}} @layer B{.x{color:green}}", "", 0x008000},
    {"@layer a.b,a..c; @layer a.c{.x{color:red}} @layer a.b{.x{color:green}}", "", 0x008000},
    {"@layer {.x{color:green}}", "", 0x008000},
    {"@layer {.x{color:red}} @layer {.x{color:green}}", "", 0x008000},
    {"@layer {.x{color:green!important}} @layer {.x{color:red!important}} .x{color:red!important}", "", 0x008000},
    {"@layer a; @layer {.x{color:red}} @layer a{.x{color:green}}", "", 0xff0000},
    {"@layer a; @layer {.x{color:red!important}} @layer a{.x{color:green!important}}", "", 0x008000},
    {"@layer { @layer x{.x{color:red}} @layer x{.x{color:green}} }", "", 0x008000},
    {"@layer { @layer x{.x{color:red}} } @layer { @layer x{.x{color:green}} }", "", 0x008000},
    {"@layer { @layer x{.x{color:red}} .x{color:green} }", "", 0x008000},
    {"@layer { .x{color:red!important} @layer x{.x{color:green!important}} }", "", 0x008000},
    {"@layer /**/ {.x{color:green}}", "", 0x008000},
    {"@layer a { @layer { @layer x{.x{color:green}} } }", "", 0x008000},
    {"@layer a { @layer {.x{--c:red}} @layer {.x{--c:green}} .x{color:var(--c)} }", "", 0x008000},
    {"@layer a.b{.x{color:red}} @layer \\61/**/.\\62 {.x{color:green}}", "", 0x008000},
    {"@layer a./**/b{.x{color:green}}", "", 0x008000},
    {"@layer a/**/ .b{.x{color:red}} .x{color:green}", "", 0x008000},
    {"@\\6c ayer a {.x{color:green}}", "", 0x008000},
    {"@L\\61 yer a,b; @layer b {.x{color:green}} @layer a {#box{color:red}}", "", 0x008000},
    {"@\\6d edia (width >= 100px) {.x{color:green}}", "", 0x008000},
    {"@\\73 upports (display:grid) {.x{color:green}}", "", 0x008000},
    {"@\\73 upports (foo{bar}) or (display:grid) {.x{color:green}}", "", 0x008000},
    {"@\\6c ayer /**/ {.x{color:green}}", "", 0x008000},
    {"@\\6c ayerx a{.x{color:red}} .x{color:green}", "", 0x008000},
    {"@\\6d ediafoo (width >= 1px){.x{color:red}} .x{color:green}", "", 0x008000},
    {"@\\73 upports (display:nonsense){.x{color:red}} .x{color:green}", "", 0x008000},
    {"@\\6c ayer a,; @layer b{.x{color:red}} @layer a{.x{color:green}}", "", 0x008000},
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
    const char html[] = "<style>@media (width >= 120px){@layer system.early{}}"
        "@layer system.late,system.early; @layer system.late{.x{--c:blue}}</style>"
        "<style>@layer system { @layer early{.x{--c:red;color:var(--c);background:var(--c);width:20px;height:20px}} }"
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

static void anonymous_media_paint(void) {
    const char html[] = "<style>body{margin:0}"
        "@\\6d edia (width >= 120px){@\\6c ayer { @layer theme {"
        ".card:has(>span.active) a{--c:red!important;--w:40px!important}}}}"
        "@layer { @layer theme {.card a{--c:blue!important;--w:20px!important}}}"
        ".card a{display:block;width:var(--w);height:20px;background:var(--c)}"
        "</style><div class=card><span class=active></span><a id=link href='#go'>Go</a></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t link = node_id(view, "link");
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        int scale = zoom / 100;
        assert(!sb_view_set_zoom(view, zoom));
        const int widths[] = {100, 150, 100};
        for (size_t state = 0; state < sizeof widths / sizeof widths[0]; ++state) {
            int width = widths[state], wide = width == 150;
            assert(!sb_view_layout(view, width * scale));
            const sb_command *fill = NULL;
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].op == SB_FILL && view->layout.commands[i].node == link)
                    fill = &view->layout.commands[i];
            assert(fill && fill->w == (wide ? 40 : 20) * scale && fill->h == 20 * scale);
            assert(sb_view_target_at(view, fill->x + 10 * scale, fill->y + scale) == link);
            assert((sb_view_target_at(view, fill->x + 30 * scale, fill->y + scale) == link) == wide);
            for (int density = 1; density <= 2; ++density) {
                int pixel_width = width * scale, height = 40 * scale, stride = pixel_width * density;
                uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
                assert(pixels);
                struct desk_canvas canvas;
                assert(!desk_canvas_init_scaled(&canvas, pixels, pixel_width, height, stride, density));
                assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,pixel_width,height}, 0));
                assert(pixels[(size_t)(fill->y + 2 * scale) * density * stride +
                              (fill->x + 18 * scale) * density] == (wide ? 0xff0000 : 0x0000ff));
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

    used = (size_t)snprintf(html, sizeof html, "<style>@layer ");
    for (int i = 0; i < 17; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "%sl%d", i ? "." : "", i);
    used += (size_t)snprintf(html + used, sizeof html - used, "{div{color:red}}</style><div></div>");
    assert(used < sizeof html);
    view = sb_srvrui_create(NULL);
    assert(view && sb_view_load_html(view, html, used) == -1);
    assert(sb_view_error(view) && strstr(sb_view_error(view), "layer depth limit"));
    sb_view_destroy(view);

    used = (size_t)snprintf(html, sizeof html, "<style>@layer root{@layer ");
    for (int i = 0; i < 16; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "%sl%d", i ? "." : "", i);
    used += (size_t)snprintf(html + used, sizeof html - used, "{div{color:red}}}</style><div></div>");
    assert(used < sizeof html);
    view = sb_srvrui_create(NULL);
    assert(view && sb_view_load_html(view, html, used) == -1);
    assert(sb_view_error(view) && strstr(sb_view_error(view), "layer depth limit"));
    sb_view_destroy(view);

    used = (size_t)snprintf(html, sizeof html, "<style>");
    for (int i = 0; i < 16; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "@media screen{");
    used += (size_t)snprintf(html + used, sizeof html - used, "@layer a{div{color:red}}");
    for (int i = 0; i < 16; ++i) html[used++] = '}';
    used += (size_t)snprintf(html + used, sizeof html - used, "</style><div></div>");
    assert(used < sizeof html);
    view = sb_srvrui_create(NULL);
    assert(view && sb_view_load_html(view, html, used) == -1);
    assert(sb_view_error(view) && strstr(sb_view_error(view), "layer depth limit"));
    sb_view_destroy(view);

    used = (size_t)snprintf(html, sizeof html, "<style>");
    for (int i = 0; i < 65; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "@layer{}");
    used += (size_t)snprintf(html + used, sizeof html - used, "</style><div></div>");
    assert(used < sizeof html);
    view = sb_srvrui_create(NULL);
    assert(view && sb_view_load_html(view, html, used) == -1);
    assert(sb_view_error(view) && strstr(sb_view_error(view), "layer limit"));
    sb_view_destroy(view);

    used = (size_t)snprintf(html, sizeof html, "<style>@media print{");
    for (int i = 0; i < 65; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "@layer{}");
    used += (size_t)snprintf(html + used, sizeof html - used, "}@layer{div{color:green}}</style><div id=box></div>");
    assert(used < sizeof html);
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 100));
    assert(view->doc.nodes[node_id(view, "box")].style.color == 0x008000);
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
    anonymous_media_paint();
    limits();
    puts("CSS layer checks passed");
    return 0;
}
