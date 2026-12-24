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

typedef struct { const char *condition; bool supported; } supports_case;
/* Unsupported values intentionally differ from browsers that implement more features. */
static const supports_case cases[] = {
    {"(display:grid)", true}, {"(display:flex)", true}, {"(display:inline grid)", true},
    {"(display:contents)", false}, {"(position:fixed)", false},
    {"(overflow:auto)", false}, {"(overflow:scroll)", false}, {"(overflow:hidden)", true},
    {"(width:calc(100% - 5px))", true}, {"(width:var(--missing))", true},
    {"(width:var(nope))", false}, {"(border:2px solid red)", true},
    {"(border:2px dashed red)", false}, {"(opacity:.5)", false},
    {"(--token:hello)", true}, {"(--empty:)", true}, {"(display:grid!important)", true},
    {"(display:grid; color:red)", false}, {"(display:grid;)", false},
    {"(display:)", false}, {"()", false},
    {"(color:red) and (display:grid)", true}, {"(display:grid) or (unrecognized:foo)", true},
    {"not (unknown:foo)", true}, {"not (display:grid)", false},
    {"(display:grid) and (color:red) or (width:1px)", false},
    {"selector(:is(div))", true}, {"not selector(:is(div))", false},
    {"(background:url(x))", false}, {"(width:min(10px, 20px))", false},
    {"(--x:{})", true}, {"(--x:[a])", true}, {"(--x:var(--z, red))", true},
    {"(overflow: auto!important)", false}, {"(overflow:clip)", true},
    {"(display:grid !garbage)", false}, {"(foo{bar}) or (display:grid)", true},
    {"selector(div)", true}, {"SELECTOR(.x > span)", true},
    {"selector(:has(>span))", true}, {"selector(:is(.x,:not(.y)))", true},
    {"selector(:is(.x,:unknown))", false}, {"selector(:where(.x,:unknown))", false},
    {"selector(:not(.x,:unknown))", false}, {"selector(:has(:has(.x)))", false},
    {"selector(:is(.x,:where(.y,:unknown)))", false},
    {"selector(div,span)", false}, {"selector(:nth-child(2 of .x, .y))", true},
    {"selector(:nth-child(2 of .x, :unknown))", false},
    {"selector(|div)", true}, {"selector(*|div)", true}, {"selector(x|div)", false},
    {"selector(::before)", false}, {"selector(:placeholder-shown)", true},
    {"selector(:valid)", true}, {"selector(:visited)", true},
    {"selector()", false}, {"selector(> div)", false},
    {"selector(.x/**/.y)", true}, {"selector(:is(.x,))", false},
    {"selector(.x >)", false}, {"selector(.x,)", false},
    {"selector(:has(> .x, :unknown))", false},
    {"not selector(:bogus)", true}, {"not (width:5nonsense)", true},
};

static void truth_table(void) {
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<style>#box{background:red;width:20px}@supports %s{#box{background:blue;width:40px}}</style>"
            "<div id=box></div>", cases[i].condition);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n) && !sb_view_layout(view, 400));
        const sb_style *style = &view->doc.nodes[node_id(view, "box")].style;
        if (style->background != (cases[i].supported ? 0x0000ff : 0xff0000) ||
            style->width != (cases[i].supported ? 40 : 20))
            fprintf(stderr, "%s got color %06x width %d expected %s\n", cases[i].condition,
                    style->background, style->width, cases[i].supported ? "supported" : "unsupported");
        assert(style->background == (cases[i].supported ? 0x0000ff : 0xff0000));
        assert(style->width == (cases[i].supported ? 40 : 20));
        sb_view_destroy(view);
    }
}

/* Check the unchanged WPT reftests' green square directly at both densities. */
static void wpt(const char *directory) {
    const char *files[] = {"001", "002", "003", "007", "010", "016", "038", "039"};
    for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
        char path[2048], html[8192];
        int n = snprintf(path, sizeof path, "%s/at-supports-%s.html", directory, files[i]);
        assert(n > 0 && (size_t)n < sizeof path);
        FILE *file = fopen(path, "rb");
        assert(file);
        size_t length = fread(html, 1, sizeof html - 1, file);
        assert(feof(file) && !ferror(file));
        fclose(file);
        html[length] = 0;
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 400));
        int count = 0;
        for (size_t node = 0; node < view->doc.count; ++node) {
            if (!view->doc.nodes[node].tag || strcmp(view->doc.nodes[node].tag, "div")) continue;
            ++count;
            if (view->doc.nodes[node].style.background != 0x008000)
                fprintf(stderr, "WPT %s div %d expected green, got %06x\n", files[i], count,
                        view->doc.nodes[node].style.background);
            assert(view->doc.nodes[node].style.background == 0x008000);
            const sb_command *fill = NULL;
            for (size_t j = 0; j < view->layout.count; ++j)
                if (view->layout.commands[j].op == SB_FILL && view->layout.commands[j].node == node)
                    fill = &view->layout.commands[j];
            assert(fill && fill->w == 100 && (fill->h == 50 || fill->h == 100) &&
                   fill->x >= 0 && fill->y >= 0 && fill->y + fill->h < 300);
            for (int density = 1; density <= 2; ++density) {
                int stride = 400 * density;
                uint32_t *pixels = calloc((size_t)stride * 300 * density, sizeof *pixels);
                assert(pixels);
                struct desk_canvas canvas;
                assert(!desk_canvas_init_scaled(&canvas, pixels, 400, 300, stride, density));
                assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,400,300}, 0));
                for (int y = 0; y < fill->h * density; ++y)
                    for (int x = 0; x < fill->w * density; ++x)
                        assert(pixels[((size_t)fill->y * density + y) * stride + fill->x * density + x] == 0x008000);
                free(pixels);
            }
        }
        assert(count == (i == 0 ? 2 : 1));
        sb_view_destroy(view);
    }
}

static const sb_command *link_text(const sb_view *view, size_t link) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *command = &view->layout.commands[i];
        if (command->op == SB_TEXT && command->link == link && command->text && !strcmp(command->text, "Go"))
            return command;
    }
    assert(!"missing link text");
    return NULL;
}

static void frame(sb_view *view, size_t link, int width, int zoom, int wide, int density) {
    assert(!sb_view_layout(view, width) && !sb_view_set_zoom(view, zoom));
    int scale = zoom / 100;
    const sb_command *text = link_text(view, link);
    assert(text->x == (wide ? 20 : 0) * scale);
    assert(sb_view_target_at(view, text->x + scale, text->y + scale) == link);
    if (wide) assert(sb_view_target_at(view, scale, text->y + scale) != link);
    int height = 60 * scale, stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    assert(pixels[(size_t)(text->y + 2 * scale) * density * stride +
                  (text->x + 18 * scale) * density] == 0x0000ff);
    free(pixels);
}

static void responsive(void) {
    const char html[] = "<style>body{margin:0}a{display:block;width:20px;height:20px;background:red}"
        "@supports (display:grid) and (display:flex){#layout{display:grid;grid-template-columns:40px 40px}"
        "a{background:blue}@media (width >= 120px){a{margin-left:20px}}}</style>"
        "<div id=layout><a id=link href='#go'>Go</a><a href='#other'>Other</a></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t link = node_id(view, "link"), layout = node_id(view, "layout");
    assert(view->doc.nodes[layout].style.grid);
    for (int density = 1; density <= 2; ++density) {
        frame(view, link, 100, 100, 0, density);
        frame(view, link, 150, 100, 1, density);
        frame(view, link, 200, 200, 0, density);
        frame(view, link, 300, 200, 1, density);
    }
    sb_view_destroy(view);
}

static void flex_render(void) {
    const char html[] = "<style>body{margin:0}a{display:block;width:20px;height:20px;background:red}"
        "@supports (display:flex){#row{display:flex}a{background:blue}}</style>"
        "<div id=row><a id=first href='#first'>Go</a><a id=second href='#second'>Go</a></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t first = node_id(view, "first"), second = node_id(view, "second");
    assert(view->doc.nodes[node_id(view, "row")].style.flex_row);
    for (int zoom = 100; zoom <= 200; zoom += 100) for (int density = 1; density <= 2; ++density) {
        int scale = zoom / 100, width = 100 * scale, height = 40 * scale, stride = width * density;
        assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, width));
        const sb_command *a = link_text(view, first), *b = link_text(view, second);
        assert(a->x == 0 && b->x == 20 * scale && a->y == b->y);
        assert(sb_view_target_at(view, a->x + scale, a->y + scale) == first);
        assert(sb_view_target_at(view, b->x + scale, b->y + scale) == second);
        uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
        assert(pixels);
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
        assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
        assert(pixels[(size_t)(a->y + 2 * scale) * density * stride + 18 * scale * density] == 0x0000ff);
        assert(pixels[(size_t)(b->y + 2 * scale) * density * stride + 38 * scale * density] == 0x0000ff);
        free(pixels);
    }
    sb_view_destroy(view);
}

static void recovery(void) {
    const char html[] = "<style>#box{width:11px;background:red}"
        "@supports (display:grid;){#box{width:99px}}"
        "@supports (display:grid){#box{width:20px}@supports (color:red){#box{height:10px}}}"
        "@supports (unsupported:foo){@media (width >= 1px){#box{width:90px}}}"
        "@supports (display:grid) and (color:red) or (width:1px){#box{width:80px}}"
        "@supports (foo{bar}) or (display:grid){#box{background:green}}"
        "#box{margin-left:3px}</style><div id=box></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 400));
    const sb_style *style = &view->doc.nodes[node_id(view, "box")].style;
    assert(style->width == 20 && style->height == 10 && style->background == 0x008000 && style->margin[3] == 3);
    sb_view_destroy(view);
}

static bool cancelled(void *context) {
    ++*(unsigned *)context;
    return true;
}

static void budget_and_depth(void) {
    const char html[] = "<style>#box{width:20px;background:red}@media (width >= 120px){"
        "@supports (display:grid) and (width:calc(100% - 5px)){#box{width:40px;background:blue}}}"
        "</style><div id=box></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t box = node_id(view, "box");
    const sb_command *old = view->layout.commands;
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_layout(view, 150) == -1 && view->layout.commands == old);
    assert(view->doc.nodes[box].style.width == 20 && view->doc.nodes[box].style.background == 0xff0000);
    unsigned polls = 0;
    budget = (sb_style_budget){.remaining = 100000, .until_poll = 1, .cancelled = cancelled, .context = &polls};
    assert(sb_view_layout(view, 150) == -1 && view->layout.commands == old && polls == 1);
    assert(sb_view_error(view) && !strcmp(sb_view_error(view), "CSS matching cancelled"));
    view->style_budget = NULL;
    assert(!sb_view_layout(view, 150) && view->doc.nodes[box].style.width == 40);
    size_t old_limit = view->limits.memory_bytes;
    old = view->layout.commands;
    view->limits.memory_bytes = view->used;
    assert(sb_view_layout(view, 100) == -1 && view->layout.commands == old &&
           view->doc.nodes[box].style.width == 40);
    view->limits.memory_bytes = old_limit;
    assert(!sb_view_layout(view, 100) && view->doc.nodes[box].style.width == 20);
    sb_view_destroy(view);

    char deep[1024];
    size_t used = (size_t)snprintf(deep, sizeof deep, "<style>@supports ");
    for (int i = 0; i < 24; ++i) deep[used++] = '(';
    used += (size_t)snprintf(deep + used, sizeof deep - used, "display:grid");
    for (int i = 0; i < 24; ++i) deep[used++] = ')';
    used += (size_t)snprintf(deep + used, sizeof deep - used, "{div{width:20px}}</style><div></div>");
    assert(used < sizeof deep);
    view = sb_srvrui_create(NULL);
    assert(view && sb_view_load_html(view, deep, used) == -1);
    assert(sb_view_error(view) && strstr(sb_view_error(view), "supports condition depth limit"));
    sb_view_destroy(view);

    /* A false outer media query never needs to evaluate its inner feature query. */
    char inactive[1400];
    int n = snprintf(inactive, sizeof inactive, "<style>@media print{%.*s}</style><div id=box></div>",
                     (int)(used - strlen("<style>") - strlen("</style><div></div>")), deep + strlen("<style>"));
    assert(n > 0 && (size_t)n < sizeof inactive);
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, inactive, (size_t)n) && !sb_view_layout(view, 100));
    sb_view_destroy(view);
}

static void selector_wpt(const char *directory) {
    const char *files[] = {"001", "003", "004", "detecting-invalid-in-logical-combinations"};
    for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
        char path[2048], html[8192];
        int n = snprintf(path, sizeof path, "%s/at-supports-selector-%s.html", directory, files[i]);
        assert(n > 0 && (size_t)n < sizeof path);
        FILE *file = fopen(path, "rb");
        assert(file);
        size_t length = fread(html, 1, sizeof html - 1, file);
        assert(feof(file) && !ferror(file));
        fclose(file);
        html[length] = 0;
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 400));
        size_t count = 0;
        for (size_t j = 0; j < view->doc.count; ++j) {
            if (!view->doc.nodes[j].tag || strcmp(view->doc.nodes[j].tag, "div")) continue;
            ++count;
            if (view->doc.nodes[j].style.background != 0x008000)
                fprintf(stderr, "selector WPT %s div %zu got %06x\n", files[i], count,
                        view->doc.nodes[j].style.background);
            assert(view->doc.nodes[j].style.background == 0x008000);
            const sb_command *fill = NULL;
            for (size_t k = 0; k < view->layout.count; ++k)
                if (view->layout.commands[k].op == SB_FILL && view->layout.commands[k].node == j)
                    fill = &view->layout.commands[k];
            assert(fill && fill->w == 100 && fill->h == 100);
            for (int density = 1; density <= 2; ++density) {
                int width = 400, height = 1200, stride = width * density;
                uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
                assert(pixels);
                struct desk_canvas canvas;
                assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
                assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
                assert(pixels[(size_t)(fill->y + 50) * density * stride +
                              (fill->x + 50) * density] == 0x008000);
                free(pixels);
            }
        }
        assert(count == (i == 3 ? 8 : 1));
        sb_view_destroy(view);
    }
}

static void selector_limits_and_forgiving(void) {
    const char forgiving[] = "<style>.ok:is(.ok,:unknown){color:blue}"
        "@supports selector(:is(.ok,:unknown)){.ok{color:red}}</style><div id=box class=ok></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, forgiving, strlen(forgiving)) && !sb_view_layout(view, 100));
    assert(view->doc.nodes[node_id(view, "box")].style.color == 0x0000ff);
    sb_view_destroy(view);

    char html[2048];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>@supports selector(:is(");
    for (int i = 0; i < 33; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "%s.x", i ? "," : "");
    used += (size_t)snprintf(html + used, sizeof html - used, ")){div{width:1px}}</style><div></div>");
    assert(used < sizeof html);
    view = sb_srvrui_create(NULL);
    assert(view && sb_view_load_html(view, html, used) == -1);
    assert(sb_view_error(view) && strstr(sb_view_error(view), "selector complexity"));
    sb_view_destroy(view);

    const char budget_html[] = "<style>#box{width:20px}@media (width >= 120px){"
        "@supports selector(:is(.a,:not(.b),.c)){#box{width:40px}}}</style><div id=box></div>";
    view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, budget_html, strlen(budget_html)) && !sb_view_layout(view, 100));
    size_t box = node_id(view, "box");
    const sb_command *old = view->layout.commands;
    sb_style_budget budget = {.remaining = 1, .until_poll = SB_STYLE_POLL};
    view->style_budget = &budget;
    assert(sb_view_layout(view, 150) == -1 && view->layout.commands == old);
    assert(view->doc.nodes[box].style.width == 20);
    unsigned polls = 0;
    budget = (sb_style_budget){.remaining = 100000, .until_poll = 1, .cancelled = cancelled, .context = &polls};
    assert(sb_view_layout(view, 150) == -1 && view->layout.commands == old && polls == 1);
    view->style_budget = NULL;
    assert(!sb_view_layout(view, 150) && view->doc.nodes[box].style.width == 40);
    sb_view_destroy(view);
}

static void selector_render(void) {
    const char html[] = "<style>body{margin:0}a{display:block;width:20px;height:20px;background:red}"
        "@supports selector(div:has(> span.active)) and (display:block){"
        "div:has(> span.active) a{margin-left:20px;background:blue}}"
        "@supports selector(:is(.ok,:unknown)){a{background:green}}"
        "@supports selector(div,span){a{background:green}}</style>"
        "<div><span id=marker></span><a id=link href='#go'>Go</a></div>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    size_t marker = node_id(view, "marker"), link = node_id(view, "link");
    for (int state = 0; state < 3; ++state) {
        assert(!sb_document_update(view, marker, state == 1 ? "active" : "", NULL));
        for (int zoom = 100; zoom <= 200; zoom += 100) {
            int scale = zoom / 100;
            assert(!sb_view_set_zoom(view, zoom) && !sb_view_layout(view, 100 * scale));
            const sb_command *text = link_text(view, link);
            assert(text->x == (state == 1 ? 20 : 0) * scale);
            assert(sb_view_target_at(view, text->x + scale, text->y + scale) == link);
            for (int density = 1; density <= 2; ++density) {
                int width = 100 * scale, height = 40 * scale, stride = width * density;
                uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
                assert(pixels);
                struct desk_canvas canvas;
                assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
                assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
                assert(pixels[(size_t)(text->y + 2 * scale) * density * stride +
                              (text->x + 18 * scale) * density] == (state == 1 ? 0x0000ff : 0xff0000));
                free(pixels);
            }
        }
    }
    sb_view_destroy(view);
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    if (argc == 3 && !strcmp(argv[2], "wpt")) { wpt(argv[1]); return 0; }
    truth_table();
    wpt(argv[1]);
    selector_wpt(argv[1]);
    selector_limits_and_forgiving();
    selector_render();
    responsive();
    flex_render();
    recovery();
    budget_and_depth();
    puts("CSS supports checks passed");
}
