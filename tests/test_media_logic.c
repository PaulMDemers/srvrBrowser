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

typedef struct { const char *query; unsigned matches; } logic_case;
/* Bits are the Chrome results at 400, 500 and 600 CSS pixels. */
static const logic_case cases[] = {
    {"(width < 500px) or (width >= 600px)", 5}, {"not (width < 500px)", 6},
    {"not (width >= 500px)", 1}, {"((width < 500px) or (width >= 600px))", 5},
    {"((width < 500px) or (width >= 600px)) and (width >= 400px)", 5},
    {"not ((width < 500px) or (width >= 600px))", 2},
    {"(width < 500px) and (width > 100px) or (width > 550px)", 0},
    {"(width < 500px) or (width > 550px) and (width < 700px)", 0},
    {"not (width < 500px) and (width > 100px)", 0},
    {"screen and ((width < 500px) or (width >= 600px))", 5},
    {"screen and (width < 500px) or (width >= 600px)", 0},
    {"only screen and (width >= 500px)", 6}, {"not screen and (width >= 500px)", 1},
    {"not print", 7}, {"print", 0}, {"not unknown", 7},
    {"not (unsupported-feature: 1)", 0}, {"(unsupported-feature: 1) or (width > 0)", 7},
    {"(unsupported-feature: 1) and (width < 500px)", 0},
    {"(unsupported-feature: 1) or (width < 500px)", 1},
    {"(width: garbage) or (width >= 500px)", 6}, {"not (width: garbage)", 0},
    {"not (width 500px)", 0}, {"(width 500px) or (min-width: 0)", 7},
    {"((width >= 0px) and (unknown)) or (width < 500px)", 1},
    {"(width >= 500px), not (width < 400px)", 7},
    {"(width > 0) or()", 0}, {"not(width>0)", 0},
    {"(width >= 0px) and(width < 700px)", 0}, {"((width >= 0px))", 7},
    {"not ()", 0}, {"unknown(blah) or (width > 0)", 7}, {"not unknown(blah)", 0},
    {"not print and (unknown)", 7}, {"not unknown and (width > 0)", 7},
    {"screen and not (width < 500px)", 6}, {"screen and not (unknown)", 0},
    {"(width < 500px) or unknown(foo)", 1},
    {"(width >= 0) and ((width < 500px) or (width >= 600px))", 5},
    {"(foo[bar]) or (width > 0)", 7}, {"(foo]) or (width > 0)", 0},
    {"(foo[)]) or (width > 0)", 0},
    {"(foo{bar}) or (width > 0)", 7}, {"(width > 0) or (foo{bar})", 7},
};

static void truth_table(void) {
    const int widths[] = {400, 500, 600};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[1024];
        int n = snprintf(html, sizeof html,
            "<style>#panel{width:20px;background:red}@media %s{#panel{width:40px;background:blue}}</style>"
            "<div id=panel></div>", cases[i].query);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *view = sb_srvrui_create(NULL);
        assert(view && !sb_view_load_html(view, html, (size_t)n));
        size_t panel = node_id(view, "panel");
        for (int j = 0; j < 3; ++j) {
            assert(!sb_view_layout(view, widths[j]));
            int expected = !!(cases[i].matches & (1u << j));
            const sb_style *style = &view->doc.nodes[panel].style;
            if (style->width != (expected ? 40 : 20) || style->background != (expected ? 0x0000ff : 0xff0000))
                fprintf(stderr, "%s at %d: got %d/%06x expected %s\n", cases[i].query, widths[j],
                        style->width, style->background, expected ? "match" : "no match");
            assert(style->width == (expected ? 40 : 20));
            assert(style->background == (expected ? 0x0000ff : 0xff0000));
        }
        sb_view_destroy(view);
    }
}

/* Read the unchanged WPT reftest and verify its original square is green. */
static void wpt(const char *directory) {
    char path[2048], html[8192];
    int n = snprintf(path, sizeof path, "%s/mq-range-001.html", directory);
    assert(n > 0 && (size_t)n < sizeof path);
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t length = fread(html, 1, sizeof html - 1, file);
    assert(feof(file) && !ferror(file));
    fclose(file);
    html[length] = 0;
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, length) && !sb_view_layout(view, 400));
    size_t node = 0;
    while (node < view->doc.count && (!view->doc.nodes[node].tag || strcmp(view->doc.nodes[node].tag, "div")))
        ++node;
    assert(node < view->doc.count && view->doc.nodes[node].style.background == 0x008000);
    const sb_command *fill = NULL;
    for (size_t i = 0; i < view->layout.count; ++i)
        if (view->layout.commands[i].op == SB_FILL && view->layout.commands[i].node == node) fill = &view->layout.commands[i];
    assert(fill && fill->w == 100 && fill->h == 100 && fill->y >= 0 && fill->y + 50 < 300);
    for (int density = 1; density <= 2; ++density) {
        int stride = 400 * density;
        uint32_t *pixels = calloc((size_t)stride * 300 * density, sizeof *pixels);
        assert(pixels);
        struct desk_canvas canvas;
        assert(!desk_canvas_init_scaled(&canvas, pixels, 400, 300, stride, density));
        assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,400,300}, 0));
        for (int y = 0; y < 100 * density; ++y)
            for (int x = 0; x < 100 * density; ++x)
                assert(pixels[((size_t)fill->y * density + y) * stride + fill->x * density + x] == 0x008000);
        free(pixels);
    }
    sb_view_destroy(view);
}

static void depth_case(int depth, uint32_t expected) {
    char html[1024];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>div{background:red}@media ");
    for (int i = 0; i < depth; ++i) html[used++] = '(';
    used += (size_t)snprintf(html + used, sizeof html - used, "width > 0px");
    for (int i = 0; i < depth; ++i) html[used++] = ')';
    used += (size_t)snprintf(html + used, sizeof html - used, "{div{background:blue}}</style><div id=box></div>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 400));
    assert(view->doc.nodes[node_id(view, "box")].style.background == expected);
    sb_view_destroy(view);
}

static void limits(void) {
    depth_case(8, 0x0000ff);
    depth_case(40, 0xff0000);
    char html[16384];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>div{background:red}@media ");
    for (int i = 0; i < 512; ++i)
        used += (size_t)snprintf(html + used, sizeof html - used, "(unknown) or ");
    used += (size_t)snprintf(html + used, sizeof html - used,
                             "(width > 0px){div{background:blue}}</style><div id=box></div>");
    assert(used < sizeof html);
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, used) && !sb_view_layout(view, 400));
    assert(view->doc.nodes[node_id(view, "box")].style.background == 0x0000ff);
    sb_view_destroy(view);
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

static void frame(sb_view *view, size_t link, int width, int zoom, int on, int density) {
    assert(!sb_view_layout(view, width) && !sb_view_set_zoom(view, zoom));
    int scale = zoom / 100;
    const sb_command *text = link_text(view, link);
    assert(text->x == (on ? 30 : 0) * scale);
    assert(sb_view_target_at(view, text->x + scale, text->y + scale) == link);
    if (on) assert(sb_view_target_at(view, scale, text->y + scale) != link);
    int height = 40 * scale, stride = width * density;
    uint32_t *pixels = calloc((size_t)stride * height * density, sizeof *pixels);
    assert(pixels);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &canvas, (struct desk_rect){0,0,width,height}, 0));
    assert(pixels[(size_t)(text->y + 2 * scale) * density * stride +
                  (text->x + 35 * scale) * density] == (on ? 0x0000ff : 0xff0000));
    free(pixels);
}

static void responsive(void) {
    const char html[] = "<style>body{margin:0}a{display:block;width:40px;height:20px;background:red}"
        "@media ((width < 500px) or (width >= 600px)) and (width >= 400px)"
        "{a{margin-left:30px;background:blue}}</style><a id=link href='#go'>Go</a>";
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 399));
    size_t link = node_id(view, "link");
    unsigned parses = view->parses;
    for (int density = 1; density <= 2; ++density) {
        frame(view, link, 399, 100, 0, density);
        frame(view, link, 400, 100, 1, density);
        frame(view, link, 499, 100, 1, density);
        frame(view, link, 500, 100, 0, density);
        frame(view, link, 599, 100, 0, density);
        frame(view, link, 600, 100, 1, density);
        frame(view, link, 798, 200, 0, density);
        frame(view, link, 800, 200, 1, density);
        frame(view, link, 998, 200, 1, density);
        frame(view, link, 1000, 200, 0, density);
        frame(view, link, 1198, 200, 0, density);
        frame(view, link, 1200, 200, 1, density);
    }
    assert(view->parses == parses);
    assert(!sb_view_layout(view, 625) && !sb_view_set_zoom(view, 125));
    assert(view->doc.nodes[link].style.background == 0xff0000);
    assert(!sb_view_layout(view, 624) && view->doc.nodes[link].style.background == 0x0000ff);
    assert(!sb_view_layout(view, 625) && view->doc.nodes[link].style.background == 0xff0000);
    const sb_command *old = view->layout.commands;
    size_t limit = view->limits.memory_bytes;
    view->limits.memory_bytes = view->used;
    assert(sb_view_layout(view, 624) == -1 && view->layout.commands == old &&
           view->doc.nodes[link].style.background == 0xff0000);
    view->limits.memory_bytes = limit;
    assert(!sb_view_layout(view, 624) && view->doc.nodes[link].style.background == 0x0000ff);
    sb_view_destroy(view);
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 3);
    if (argc == 3 && !strcmp(argv[2], "wpt")) {
        wpt(argv[1]);
        return 0;
    }
    truth_table();
    wpt(argv[1]);
    limits();
    responsive();
    puts("media condition logic passed");
}
