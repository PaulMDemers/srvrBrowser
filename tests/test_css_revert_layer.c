#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *name, *css, *style; unsigned expected; } sample;
static const sample samples[] = {
    {"normal", "@layer a,b;@layer a{.x{color:blue}}@layer b{.x{color:red;color:revert-layer}}", "", 0x0000ff},
    {"important", "@layer a,b;@layer a{.x{color:red;color:revert-layer!important}}@layer b{.x{color:green!important}}.x{color:blue!important}", "", 0},
    {"inline-important", "@layer a{.x{color:green!important}}.x{color:red!important}", "color:revert-layer!important", 0x008000},
    {"inline-important-var", "@layer a{.x{color:green!important}}.x{color:red!important}", "color:var(--missing,revert-layer)!important", 0x008000},
    {"unsupported-shorthand", "@layer a{.x{color:green}}.x{animation:revert-layer;unknown:revert-layer}", "", 0x008000},
    {"slow-nonrollback", "@layer a{.unused{width:revert-layer}}.x{--x:var(--missing,green);color:var(--x,blue)}", "", 0x008000},
    {"slow-cycle", "@layer a{.unused{width:revert-layer}}.x{--x:var(--y);--y:var(--x);color:var(--x,blue)}", "", 0x0000ff},
    {"direct-var-fallback", "@layer a,b;@layer a{.x{color:green}}@layer b{.x{color:var(--missing,revert-layer)}}", "", 0x008000},
    {"custom-direct", "@layer a,b;@layer a{.x{--v:green}}@layer b{.x{--v:red;--v:revert-layer}}.x{color:var(--v,blue)}", "", 0x008000},
    {"custom-computed", "@layer a,b;@layer a{.x{--v:green}}@layer b{.x{--v:var(--missing,revert-layer)}}.x{color:var(--v,blue)}", "", 0x008000},
    {"nested", "@layer a{.x{color:blue}@layer b{.x{color:red}}.x{color:revert-layer}}", "", 0xff0000},
    {"dependent", "@layer a,b;@layer a{.x{--v:green}}@layer b{.x{--v:var(--missing,revert-layer);--w:var(--v)}}.x{color:var(--w,blue)}", "", 0x008000},
    {"cycle", "@layer a,b;@layer a{.x{--v:green}}@layer b{.x{--v:var(--z,revert-layer);--z:var(--v)}}.x{color:var(--v,blue)}", "", 0x0000ff},
    {"all", "@layer a,b;@layer a{.x{color:green}}@layer b{.x{color:red;all:revert-layer}}", "", 0x008000},
    {"all-var", "@layer a,b;@layer a{.x{color:green}}@layer b{.x{color:red;all:var(--missing,revert-layer)}}", "", 0x008000},
    {"escaped-direct", "@layer a,b;@layer a{.x{color:green}}@layer b{.x{color:red;color:\\72 evert-layer}}", "", 0x008000},
    {"escaped-var", "@layer a,b;@layer a{.x{color:green}}@layer b{.x{color:var(--missing,\\72 evert-layer)}}", "", 0x008000},
    {"escaped-custom", "@layer a,b;@layer a{.x{--v:green}}@layer b{.x{--v:\\72 evert-layer}}.x{color:var(--v,blue)}", "", 0x008000},
    {"escaped-custom-var", "@layer a,b;@layer a{.x{--v:green}}@layer b{.x{--v:var(--missing,\\72 evert-layer)}}.x{color:var(--v,blue)}", "", 0x008000},
    {"escaped-inline-important", "@layer a{.x{color:green!important}}", "color:\\72 evert-layer!important", 0x008000},
    {"escaped-origin", "@layer a{.x{color:green}} .x{color:\\72 evert}", "", 0},
    {"escaped-near-miss", ".x{color:green;color:\\72 evert-layerx}", "", 0x008000},
    {"escaped-middle", "@layer a,b;@layer a{.x{color:green}}@layer b{.x{color:red;color:revert\\2d layer}}", "", 0x008000},
    {"escaped-comment", "@layer a,b;@layer a{.x{color:green}}@layer b{.x{color:red;color:/**/\\72 evert-layer/**/}}", "", 0x008000},
    {"escaped-quoted", ".x{--v:'\\72 evert-layer';color:var(--v,green)}", "", 0},
    {"escaped-inline-var", "@layer a{.x{color:green!important}}", "color:var(--missing,\\72 evert-layer)!important", 0x008000},
    {"escaped-supports", "@supports (color:\\72 evert-layer){.x{color:green}}", "", 0x008000},
    {"escaped-shorthand", "@layer a,b;@layer a{.x{color:green}}@layer b{.x{color:red;all:\\72 evert-layer}}", "", 0x008000},
    {"origin-revert", "@layer a{.x{color:green}} .x{color:red;color:revert}", "", 0},
    {"all-var-origin", "@layer a{.x{color:green}} .x{color:red;all:var(--missing,revert)}", "", 0},
    {"custom-origin", "body{--v:blue}@layer a{.x{--v:green}}.x{--v:revert;color:var(--v)}", "", 0x0000ff},
    {"inline-normal", "@layer a{.x{color:blue}}.x{color:green}", "color:revert-layer", 0x008000},
};
static void matrix(bool custom) {
    static const char *const values[] = {NULL, "red", "red!important", "green", "green!important",
                                          "revert-layer", "revert-layer!important"};
    for (int combination = 0; combination < 2401; ++combination) {
        int a = combination % 7;
        int b = combination / 7 % 7;
        int u = combination / 49 % 7;
        int in = combination / 343;
        int indices[] = {a, b, u, in};
        int active[] = {a != 0, b != 0, u != 0, in != 0};
        char css[1024];
        size_t used = (size_t)snprintf(css, sizeof css, "@layer a,b;");
        const char *property = custom ? "--v" : "color";
        if (a) used += (size_t)snprintf(css + used, sizeof css - used, "@layer a{.x{%s:%s}}", property, values[a]);
        if (b) used += (size_t)snprintf(css + used, sizeof css - used, "@layer b{.x{%s:%s}}", property, values[b]);
        if (u) used += (size_t)snprintf(css + used, sizeof css - used, ".x{%s:%s}", property, values[u]);
        if (custom) used += (size_t)snprintf(css + used, sizeof css - used, ".x{color:var(--v,blue)}");
        unsigned expected = custom ? 0x0000ff : 0;
        for (;;) {
            int best = -1;
            for (int i = 0; i < 4; ++i) {
                if (!active[i]) continue;
                int important = indices[i] == 2 || indices[i] == 4 || indices[i] == 6;
                int old_important = best >= 0 && (indices[best] == 2 || indices[best] == 4 || indices[best] == 6);
                if (best < 0 || important > old_important ||
                    (important == old_important &&
                     (i == 3 || (best != 3 && (important ? i < best : i > best))))) best = i;
            }
            if (best < 0) break;
            int value = indices[best];
            if (value < 5) { expected = value <= 2 ? 0xff0000 : 0x008000; break; }
            if (best == 3) active[3] = 0;
            else for (int i = 0; i < 4; ++i)
                if (indices[i] == 2 || indices[i] == 4 || indices[i] == 6 || i >= best) active[i] = 0;
        }
        char html[1400];
        int n = snprintf(html, sizeof html, "<style>%s</style><div class=x id=box style='%s%s%s'></div>",
                         css, in ? property : "", in ? ":" : "", in ? values[in] : "");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 200));
        unsigned actual = 0xffffffff;
        for (size_t i = 0; i < view->doc.count; ++i)
            if (!strcmp(view->doc.nodes[i].id, "box")) actual = view->doc.nodes[i].style.color;
        if (actual != expected)
            fprintf(stderr, "matrix custom=%d %d,%d,%d,%d got %06x expected %06x\n",
                    custom, a, b, u, in, actual, expected);
        assert(actual == expected);
        sb_view_destroy(view);
    }
}

static void shorthand(void) {
    const char html[] = "<style>@layer a,b; @layer a{.x{background:green; font:18px/24px serif; width:30px}}"
        "@layer b{.x{background:red; background:revert-layer; font:30px/40px serif; font:revert-layer;"
        "width:40px; width:var(--missing,revert-layer)}}"
        "@supports (font:revert-layer){.x{height:10px}}</style><div id=box class=x></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    for (size_t i = 0; i < view->doc.count; ++i) if (!strcmp(view->doc.nodes[i].id, "box")) {
        const sb_style *style = &view->doc.nodes[i].style;
        assert(style->background == 0x008000 && style->font_size == 18 && style->line_height == 24000);
        assert(style->width == 30 && style->height == 10);
    }
    sb_view_destroy(view);
}

/* CSS Text 3 defines text-align as a shorthand that resets text-align-last.
 * Current Chrome preserves the last-line value here; this exercises the
 * normative shorthand expansion rather than that browser discrepancy. */
static void text_align_shorthand(void) {
    const char html[] = "<style>@layer a,b; @layer a{.x{text-align-last:right}}"
        "@layer b{.x{text-align-last:left} #direct{text-align:revert-layer}"
        "#variable{text-align:var(--missing,revert-layer)}}</style>"
        "<div id=direct class=x>hi</div><div id=variable class=x>hi</div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    int seen = 0;
    for (size_t i = 0; i < view->doc.count; ++i) {
        const char *id = view->doc.nodes[i].id;
        if (strcmp(id, "direct") && strcmp(id, "variable")) continue;
        ++seen;
        assert(view->doc.nodes[i].style.text_align_last == SB_ALIGN_RIGHT);
    }
    assert(seen == 2);
    sb_view_destroy(view);
}

static void all_keywords(void) {
    static const struct { const char *value; unsigned color; int font; sb_display display; } cases[] = {
        {"inherit", 0x008000, 18, SB_BLOCK},
        {"initial", 0, 16, SB_INLINE},
        {"unset", 0x008000, 18, SB_INLINE},
        {"var(--missing,initial)", 0, 16, SB_INLINE},
        /* CSS Values 5 parses the substituted shorthand; red is invalid
         * for all, so its longhands unset. Current Chrome gives color red. */
        {"var(--missing,red)", 0x008000, 18, SB_INLINE},
        {"var(--missing,revert-layer)", 0x008000, 18, SB_BLOCK},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[1024];
        int n = snprintf(html, sizeof html, "<style>body{color:green;font-size:18px}"
            "#box{color:red;font-size:30px;display:block;all:%s}</style><div id=box></div>", cases[i].value);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 200));
        for (size_t j = 0; j < view->doc.count; ++j) if (!strcmp(view->doc.nodes[j].id, "box")) {
            const sb_style *style = &view->doc.nodes[j].style;
            if (style->color != cases[i].color || style->font_size != cases[i].font || style->display != cases[i].display)
                fprintf(stderr, "all:%s got color=%06x font=%d display=%d\n", cases[i].value,
                        style->color, style->font_size, style->display);
            assert(style->color == cases[i].color && style->font_size == cases[i].font && style->display == cases[i].display);
        }
        sb_view_destroy(view);
    }
}

static void all_inherit_properties(void) {
    const char html[] = "<style>#parent{display:flex;background:green;border:4px solid red;"
        "margin:3px;padding:5px;position:relative;inset:4px;font-size:24px;line-height:30px;"
        "text-align:right;object-position:10% 20%;width:80px;height:40px;gap:7px;"
        "flex:2 3 15px;overflow:hidden}#child{all:inherit}</style>"
        "<div id=parent><div id=child></div></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    const sb_style *a = NULL, *b = NULL;
    for (size_t i = 0; i < view->doc.count; ++i) {
        if (!strcmp(view->doc.nodes[i].id, "parent")) a = &view->doc.nodes[i].style;
        if (!strcmp(view->doc.nodes[i].id, "child")) b = &view->doc.nodes[i].style;
    }
    assert(a && b);
    assert(a->display == b->display && a->flex_row == b->flex_row);
    assert(a->background == b->background && a->has_background == b->has_background);
    assert(!memcmp(a->margin, b->margin, sizeof a->margin));
    assert(!memcmp(a->padding, b->padding, sizeof a->padding));
    assert(!memcmp(a->border_widths, b->border_widths, sizeof a->border_widths));
    assert(!memcmp(a->border_colors, b->border_colors, sizeof a->border_colors));
    assert(a->border_solid == b->border_solid && a->font_size == b->font_size && a->line_height == b->line_height);
    assert(a->position == b->position && !memcmp(a->inset, b->inset, sizeof a->inset));
    assert(a->text_align == b->text_align && a->object_x == b->object_x && a->object_y == b->object_y);
    assert(a->width == b->width && a->height == b->height && a->gap == b->gap && a->row_gap == b->row_gap);
    assert(a->flex == b->flex && a->flex_shrink == b->flex_shrink && a->flex_basis == b->flex_basis);
    assert(a->clip_overflow == b->clip_overflow);
    sb_view_destroy(view);
}

static void shorthand_slots(void) {
    const char html[] = "<style>@layer a,b; @layer a {.x{display:block;margin:4px;padding:3px;"
        "border:2px solid green; font:18px/24px serif; gap:5px 6px; flex:2 3 15px;"
        "flex-flow:row wrap; text-decoration:underline green; object-position:20% 30%;"
        "position:relative; inset:7px 8px 9px 10px;}}"
        "@layer b{#second{margin:11px;margin:revert-layer;padding:12px;padding:revert-layer;"
        "border:9px solid red;border:revert-layer;font:30px/40px serif;font:var(--missing,revert-layer);"
        "gap:13px;gap:var(--missing,revert-layer);flex:4 5 30px;flex:revert-layer;"
        "flex-flow:column nowrap;flex-flow:revert-layer;text-decoration:line-through red;"
        "text-decoration:revert-layer;object-position:90% 80%;object-position:revert-layer;"
        "inset:20px;inset:revert-layer}}"
        "</style><div id=first class=x></div><div id=second class=x></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    const sb_style *a = NULL, *b = NULL;
    for (size_t i = 0; i < view->doc.count; ++i) {
        if (!strcmp(view->doc.nodes[i].id, "first")) a = &view->doc.nodes[i].style;
        if (!strcmp(view->doc.nodes[i].id, "second")) b = &view->doc.nodes[i].style;
    }
    assert(a && b);
    assert(!memcmp(a->margin, b->margin, sizeof a->margin));
    assert(!memcmp(a->padding, b->padding, sizeof a->padding));
    assert(!memcmp(a->border_widths, b->border_widths, sizeof a->border_widths));
    assert(!memcmp(a->border_colors, b->border_colors, sizeof a->border_colors));
    assert(a->border_solid == b->border_solid && a->font_size == b->font_size && a->line_height == b->line_height);
    assert(a->gap == b->gap && a->row_gap == b->row_gap);
    assert(a->flex == b->flex && a->flex_shrink == b->flex_shrink && a->flex_basis == b->flex_basis);
    assert(a->flex_column == b->flex_column && a->flex_wrap == b->flex_wrap);
    assert(a->decoration_line == b->decoration_line && a->decoration_color == b->decoration_color);
    assert(a->object_x == b->object_x && a->object_y == b->object_y);
    assert(!memcmp(a->inset, b->inset, sizeof a->inset));
    sb_view_destroy(view);
}

static void bounded_chains(void) {
    char html[16384];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>@layer l0{.x{color:green}}");
    for (int i = 1; i < 64; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used,
                                "@layer l%d{.x{color:red;color:revert-layer}}", i);
    used += (size_t)snprintf(html + used, sizeof html - used, "</style><div id=box class=x></div>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 200));
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, "box")) assert(view->doc.nodes[i].style.color == 0x008000);
    sb_view_destroy(view);

    used = (size_t)snprintf(html, sizeof html, "<style>@layer a,b;@layer a{.x{");
    for (int i = 0; i < 64; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "--v%d:green;", i);
    used += (size_t)snprintf(html + used, sizeof html - used, "}}@layer b{.x{");
    for (int i = 0; i < 64; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "--v%d:var(--missing,revert-layer);", i);
    used += (size_t)snprintf(html + used, sizeof html - used,
                             "}}.x{color:var(--v63)}</style><div id=box class=x></div>");
    assert(used < sizeof html);
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 200));
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, "box")) assert(view->doc.nodes[i].style.color == 0x008000);
    sb_view_destroy(view);
}

static void scopes(void) {
    const char html[] = "<style>body{--v:blue}@layer a{.one{--v:green}.two{--v:red}}"
        "@layer b{.one{--v:revert}.two{--v:var(--missing,revert-layer)}}"
        ".child{color:var(--v)}</style><div class=one><span id=one class=child></span></div>"
        "<div class=two><span id=two class=child></span></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    int seen = 0;
    for (size_t i = 0; i < view->doc.count; ++i) {
        if (!strcmp(view->doc.nodes[i].id, "one")) {
            assert(view->doc.nodes[i].style.color == 0x0000ff); ++seen;
        } else if (!strcmp(view->doc.nodes[i].id, "two")) {
            assert(view->doc.nodes[i].style.color == 0xff0000); ++seen;
        }
    }
    assert(seen == 2);
    sb_view_destroy(view);
}

static void default_work_limit(void) {
    const size_t capacity = 65536;
    char *html = calloc(capacity, 1);
    assert(html);
    size_t used = (size_t)snprintf(html, capacity, "<style>@media(width >= 120px){@layer l0{.x{color:green}}");
    for (int i = 1; i < 64; ++i)
        used += (size_t)snprintf(html + used, capacity - used, "@layer l%d{.x{color:revert-layer}}", i);
    used += (size_t)snprintf(html + used, capacity - used, "}</style>");
    for (int i = 0; i < 1100; ++i)
        used += (size_t)snprintf(html + used, capacity - used, "<div class=x></div>");
    assert(used < capacity);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 100));
    const sb_command *old = view->layout.commands;
    assert(sb_view_layout(view, 150) == -1 && view->layout.commands == old);
    assert(sb_view_error(view) && !strcmp(sb_view_error(view), "CSS work limit exceeded"));
    sb_view_destroy(view);
    free(html);
}

static size_t box_id(const sb_view *view) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, "box")) return i;
    assert(!"missing box");
    return 0;
}

static void live_and_budget(void) {
    const char html[] = "<style>body{margin:0}@layer a,b;"
        "@layer a{a{display:block;width:20px;height:20px;background:blue}}"
        "@layer b{a{width:40px;background:red} @media(width >= 120px){"
        "a{width:\\72 evert-layer;background:\\72 evert-layer}}}</style><a id=box href='#go'>Go</a>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t box = box_id(view);
    const sb_command *old = view->layout.commands;
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_layout(view, 150) == -1 && view->layout.commands == old);
    assert(view->doc.nodes[box].style.width == 40 && view->doc.nodes[box].style.background == 0xff0000);
    view->style_budget = NULL;
    size_t limit = view->limits.memory_bytes;
    view->limits.memory_bytes = view->used;
    assert(sb_view_layout(view, 150) == -1 && view->layout.commands == old);
    assert(view->doc.nodes[box].style.width == 40 && view->doc.nodes[box].style.background == 0xff0000);
    view->limits.memory_bytes = limit;
    for (int zoom = 100; zoom <= 200; zoom += 100) {
        int scale = zoom / 100;
        assert(!sb_view_set_zoom(view, zoom));
        const int widths[] = {100, 150, 100};
        for (size_t state = 0; state < sizeof widths / sizeof widths[0]; ++state) {
            int width = widths[state], wide = width == 100;
            assert(!sb_view_layout(view, width * scale));
            const sb_command *fill = NULL;
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].op == SB_FILL && view->layout.commands[i].node == box)
                    fill = &view->layout.commands[i];
            assert(fill && fill->w == (wide ? 40 : 20) * scale && fill->h == 20 * scale);
            assert((sb_view_target_at(view, fill->x + 30 * scale, fill->y + scale) == box) == wide);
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

static void class_change(void) {
    const char html[] = "<style>body{margin:0}@layer a,b;"
        "@layer a{a{display:block;width:20px;height:20px;background:blue}}"
        "@layer b{a{width:40px;background:red}a.active{width:revert-layer;background:revert-layer}}"
        "</style><a id=box href='#go'>Go</a>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t box = box_id(view);
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, box, state == 1 ? "active" : "", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100) {
            int scale = zoom / 100, width = 100 * scale;
            assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
            const sb_command *fill = NULL;
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].op == SB_FILL && view->layout.commands[i].node == box)
                    fill = &view->layout.commands[i];
            assert(fill && fill->w == (state == 1 ? 20 : 40) * scale);
            assert((sb_view_target_at(view, 30 * scale, scale) == box) == (state != 1));
            for (int density = 1; density <= 2; ++density) {
                int height = 40 * scale, stride = width * density;
                uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
                assert(pixels);
                struct desk_canvas canvas;
                assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
                assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
                assert(pixels[(size_t)2 * scale * density * stride + 18 * scale * density] ==
                       (state == 1 ? 0x0000ff : 0xff0000));
                free(pixels);
            }
        }
    }
    sb_view_destroy(view);
}

/* Unchanged WPT cases at revision 146d8da75992b51c71af28aedcd679e6bb26761c
 * use a 100px green square as their reference; each blob matches the pin. */
static void wpt(const char *directory) {
    const char *files[] = {"001", "002", "003", "005", "007", "009", "012"};
    for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
        char path[2048], html[4096];
        int n = snprintf(path, sizeof path, "%s/revert-layer-%s.html", directory, files[i]);
        assert(n > 0 && (size_t)n < sizeof path);
        FILE *file = fopen(path, "rb");
        assert(file);
        size_t length = fread(html, 1, sizeof html - 1, file);
        assert(feof(file) && !ferror(file));
        fclose(file);
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 400));
        size_t target = 0;
        for (size_t j = 0; j < view->doc.count; ++j)
            if (!strcmp(view->doc.nodes[j].id, "target")) target = j;
        assert(target);
        const sb_command *fill = NULL;
        for (size_t j = 0; j < view->layout.count; ++j)
            if (view->layout.commands[j].op == SB_FILL && view->layout.commands[j].node == target)
                fill = &view->layout.commands[j];
        assert(fill && fill->w == 100 && fill->h == 100 && fill->y + 100 <= 400);
        for (int density = 1; density <= 2; ++density) {
            int stride = 400 * density;
            uint32_t *pixels = calloc((size_t)stride * 400 * density, sizeof *pixels);
            assert(pixels);
            struct desk_canvas canvas;
            assert(!desk_canvas_init_scaled(&canvas, pixels, 400, 400, stride, density));
            assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,400,400}, 0));
            for (int y = 0; y < 100 * density; ++y)
                for (int x = 0; x < 100 * density; ++x)
                    assert(pixels[(size_t)(fill->y * density + y) * stride + fill->x * density + x] == 0x008000);
            free(pixels);
        }
        sb_view_destroy(view);
    }
}

/* Check the longhand and shorthand portions of the unchanged WPT harness case
 * at revision 146d8da75992b51c71af28aedcd679e6bb26761c (blob verified).
 * The custom-property result is covered by the separate native samples. */
static void wpt_variable_fallback(const char *directory) {
    char path[2048], html[4096];
    int n = snprintf(path, sizeof path, "%s/../css-variables/revert-layer-in-fallback.html", directory);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t length = fread(html, 1, sizeof html - 1, file);
    assert(feof(file) && !ferror(file));
    fclose(file);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 200));
    int seen = 0;
    for (size_t i = 0; i < view->doc.count; ++i) if (!strcmp(view->doc.nodes[i].id, "child")) {
        const sb_style *style = &view->doc.nodes[i].style;
        for (int side = 0; side < 4; ++side) assert(style->margin[side] == 1);
        assert(style->padding[3] == 1);
        ++seen;
    }
    assert(seen == 1);
    sb_view_destroy(view);
}

/* Native checks of three pinned origin-default reftests and the initial,
 * changed, and restored states of the original script-driven WPT case. */
static void wpt_origin(const char *directory) {
    const char *files[] = {"revert-layer-006.html", "revert-val-001.html", "revert-val-002.html", "revert-val-004.html"};
    for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
        char path[2048], html[4096];
        int n = snprintf(path, sizeof path, "%s/%s", directory, files[i]);
        assert(n > 0 && (size_t)n < sizeof path);
        FILE *file = fopen(path, "rb");
        assert(file);
        size_t length = fread(html, 1, sizeof html, file);
        assert(feof(file) && !ferror(file));
        fclose(file);
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 400));
        size_t outer = 0, inner = 0;
        for (size_t j = 0; j < view->doc.count; ++j) {
            if (!strcmp(view->doc.nodes[j].id, "outer")) outer = j;
            if (!strcmp(view->doc.nodes[j].id, i == 3 ? "div" : "inner")) inner = j;
        }
        assert(inner);
        if (i == 3) {
            assert(view->doc.nodes[inner].style.display == SB_INLINE);
            assert(!sb_document_update(view, inner, "revert", NULL));
            assert(view->doc.nodes[inner].style.display == SB_BLOCK);
            assert(!sb_document_update(view, inner, "", NULL));
            assert(view->doc.nodes[inner].style.display == SB_INLINE);
        } else {
            assert(outer && view->doc.nodes[inner].style.display == SB_BLOCK);
            const sb_command *fill = NULL;
            for (size_t j = 0; j < view->layout.count; ++j)
                if (view->layout.commands[j].op == SB_FILL && view->layout.commands[j].node == outer)
                    fill = &view->layout.commands[j];
            assert(fill && fill->w == 100 && fill->h == 100 && fill->y + 100 < 400);
            for (int density = 1; density <= 2; ++density) {
                int stride = 400 * density;
                uint32_t *pixels = calloc((size_t)stride * 400 * density, sizeof *pixels);
                assert(pixels);
                struct desk_canvas canvas;
                assert(!desk_canvas_init_scaled(&canvas, pixels, 400, 400, stride, density));
                assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,400,400}, 0));
                for (int y = 0; y < 100 * density; ++y)
                    for (int x = 0; x < 100 * density; ++x)
                        assert(pixels[(size_t)(fill->y * density + y) * stride + fill->x * density + x] == 0x008000);
                free(pixels);
            }
        }
        sb_view_destroy(view);
    }
}

int main(int argc, char **argv) {
    assert(argc == 2);
    for (size_t i = 0; i < sizeof samples / sizeof samples[0]; ++i) {
        char html[4096];
        int n = snprintf(html, sizeof html, "<style>%s</style><div id=box class=x style='%s'></div>", samples[i].css, samples[i].style);
        sb_view *view = sb_srvrui_create(NULL);
        if (!view || sb_view_load_html(view, html, (size_t)n) || sb_view_layout(view, 200)) return 1;
        for (size_t j = 0; j < view->doc.count; ++j) if (!strcmp(view->doc.nodes[j].id, "box")) {
            unsigned actual = view->doc.nodes[j].style.color;
            if (samples[i].expected != actual)
                fprintf(stderr, "%s expected=%06x actual=%06x\n", samples[i].name, samples[i].expected, actual);
            assert(samples[i].expected == actual);
        }
        sb_view_destroy(view);
    }
    matrix(false);
    matrix(true);
    shorthand();
    text_align_shorthand();
    all_keywords();
    all_inherit_properties();
    shorthand_slots();
    bounded_chains();
    scopes();
    default_work_limit();
    live_and_budget();
    class_change();
    wpt(argv[1]);
    wpt_variable_fallback(argv[1]);
    wpt_origin(argv[1]);
}
