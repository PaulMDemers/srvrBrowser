#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { int mode, zero_calls; } metric_context;

/* The zero advance intentionally does not scale linearly between zoom levels. */
static sb_metrics metrics(void *opaque, int size, const char *text) {
    metric_context *ctx = opaque;
    if (!strcmp(text, "0")) {
        ++ctx->zero_calls;
        if (ctx->mode == 1) return (sb_metrics){-1, size, 0};
        if (ctx->mode == 2) return (sb_metrics){7, -1, 0};
        if (ctx->mode == 3) return (sb_metrics){3000, size, 0};
        return (sb_metrics){size == 24 ? 13 : size == 20 ? 11 : size == 30 ? 17 : 7, size, 0};
    }
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}

static size_t element(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (view->doc.nodes[i].tag && !strcmp(view->doc.nodes[i].id, id)) return i;
    assert(0 && "missing element");
    return 0;
}

static int background_width(const sb_view *view, const char *id, uint32_t color) {
    size_t node = element(view, id);
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_FILL && c->node == node && c->color == color) return c->w;
    }
    assert(0 && "missing background");
    return -1;
}

static void expected_widths(const sb_view *v, int zero) {
    assert(background_width(v, "width", 0x111111) == 10 * zero);
    assert(background_width(v, "max", 0x222222) == 5 * zero);
    assert(background_width(v, "box", 0x333333) == 10 * zero);
    assert(background_width(v, "flex", 0x444444) == 4 * zero);
    assert(background_width(v, "fraction", 0x555555) == (3 * zero + 1) / 2);
}

static int command_width(const sb_view *v, const char *id, sb_op op) {
    size_t node = element(v, id);
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == op)
            return v->layout.commands[i].w;
    assert(0 && "missing replaced element command");
    return -1;
}

static void replaced_widths(void) {
    /* One 24-bit pixel, including its four-byte padded scanline. */
    static const unsigned char bmp[58] = {
        'B', 'M', 58, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,
        40, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 24, 0,
        0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0
    };
    static const char html[] =
        "<style>input,img{font-size:16px}</style>"
        "<input id=field style='width:3ch'>"
        "<input id=fieldcap style='width:10ch;max-width:4ch'>"
        "<img id=image src=x style='width:3ch'>"
        "<img id=imagecap src=x style='width:10ch;max-width:5ch'>";
    metric_context context = {0};
    sb_view *v = sb_view_create(metrics, &context, NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1));
    assert(!sb_decode_bmp(&v->doc, &v->doc.nodes[element(v, "image")], bmp, sizeof bmp));
    assert(!sb_decode_bmp(&v->doc, &v->doc.nodes[element(v, "imagecap")], bmp, sizeof bmp));
    assert(!sb_view_layout(v, 400));
    assert(command_width(v, "field", SB_FIELD) == 21 && command_width(v, "fieldcap", SB_FIELD) == 28);
    assert(command_width(v, "image", SB_IMAGE) == 21 && command_width(v, "imagecap", SB_IMAGE) == 35);
    assert(!sb_view_set_zoom(v, 150));
    assert(command_width(v, "field", SB_FIELD) == 39 && command_width(v, "fieldcap", SB_FIELD) == 52);
    assert(command_width(v, "image", SB_IMAGE) == 39 && command_width(v, "imagecap", SB_IMAGE) == 65);
    sb_view_destroy(v);
}

static void minimum_widths(void) {
    static const char html[] =
        "<div style='font-size:16px;min-width:4ch'>"
        "<div id=child style='font-size:20px;width:1px;min-width:inherit;height:10px;background:red'>"
        "<div id=grandchild style='font-size:12px;width:1px;min-width:inherit;height:5px;background:blue'></div>"
        "</div></div>"
        "<input id=minimum style='font-size:16px;width:2ch;min-width:4ch;max-width:3ch'>";
    metric_context context = {0};
    sb_view *v = sb_view_create(metrics, &context, NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1) && !sb_view_layout(v, 300));
    assert(background_width(v, "child", 0xff0000) == 28 &&
           background_width(v, "grandchild", 0x0000ff) == 28 &&
           command_width(v, "minimum", SB_FIELD) == 28);
    assert(!sb_view_set_zoom(v, 150));
    assert(background_width(v, "child", 0xff0000) == 52 &&
           background_width(v, "grandchild", 0x0000ff) == 52 &&
           command_width(v, "minimum", SB_FIELD) == 52);
    sb_view_destroy(v);
}

static void fractional_control_widths(void) {
    static const char html[] =
        "<div style='width:400px'><input id=percent style='width:12.5%'></div>"
        "<div style='width:400px'><input id=minpercent style='width:1px;min-width:25.25%'></div>"
        "<div style='width:400px'><input id=maxpercent style='width:200px;max-width:12.5%'></div>"
        "<div style='width:400px'><select id=choice style='width:33.33%'><option>One</option></select></div>"
        "<div style='width:400px'><button id=button style='width:12.5%'>Go</button></div>";
    metric_context context = {0};
    sb_view *v = sb_view_create(metrics, &context, NULL);
    assert(v && !sb_view_load_html(v, html, sizeof html - 1) && !sb_view_layout(v, 800));
    assert(command_width(v, "percent", SB_FIELD) == 50);
    assert(command_width(v, "minpercent", SB_FIELD) == 101);
    assert(command_width(v, "maxpercent", SB_FIELD) == 50);
    assert(command_width(v, "choice", SB_CHOICE) == 133);
    assert(command_width(v, "button", SB_BUTTON) == 50);
    assert(!sb_view_set_zoom(v, 200) && !sb_view_layout(v, 1600));
    assert(command_width(v, "percent", SB_FIELD) == 100);
    assert(command_width(v, "minpercent", SB_FIELD) == 202);
    assert(command_width(v, "maxpercent", SB_FIELD) == 100);
    assert(command_width(v, "choice", SB_CHOICE) == 267);
    assert(command_width(v, "button", SB_BUTTON) == 100);
    sb_view_destroy(v);
}

int main(void) {
    static const char page[] =
        "<style>div{font-size:16px;height:10px}"
        "#width{width:10ch;background:#111111}"
        "#max{width:40ch;max-width:5ch;background:#222222}"
        "#box{width:10ch;box-sizing:border-box;padding:3px;border:2px solid black;background:#333333}"
        "#row{display:flex}#flex{width:4ch;background:#444444}"
        "#fraction{width:1.5ch;background:#555555}</style>"
        "<div id=width></div><div id=max></div><div id=box></div>"
        "<div id=row><div id=flex></div></div><div id=fraction></div>";
    static const char overflow[] = "<div style='width:1000000ch;height:10px;background:red'></div>";
    metric_context context = {0};
    sb_view *v = sb_view_create(metrics, &context, NULL);
    assert(v && !sb_view_load_html(v, page, sizeof page - 1));
    assert(!sb_view_layout(v, 300));
    expected_widths(v, 7);
    assert(context.zero_calls > 0);
    assert(!sb_view_layout(v, 220));
    expected_widths(v, 7);
    assert(!sb_view_set_zoom(v, 150));
    expected_widths(v, 13);

    sb_node *saved_nodes = v->doc.nodes;
    sb_command *saved_commands = v->layout.commands;
    size_t saved_used = v->used;
    uint64_t saved_reflows = v->reflows, saved_parses = v->parses;
    int saved_height = sb_view_height(v);
    for (int mode = 1; mode <= 2; ++mode) {
        context.mode = mode;
        assert(sb_view_layout(v, 240) == -1);
        assert(!strcmp(sb_view_error(v), "invalid text metrics"));
        assert(v->doc.nodes == saved_nodes && v->layout.commands == saved_commands &&
               v->layout.width == 220 && v->used == saved_used && v->reflows == saved_reflows &&
               v->parses == saved_parses && sb_view_height(v) == saved_height && sb_view_zoom(v) == 150);
        expected_widths(v, 13);
    }
    context.mode = 3;
    assert(sb_view_load_html(v, overflow, sizeof overflow - 1) == -1);
    assert(!strcmp(sb_view_error(v), "layout coordinate overflow"));
    assert(v->doc.nodes == saved_nodes && v->layout.commands == saved_commands &&
           v->layout.width == 220 && v->used == saved_used && v->reflows == saved_reflows &&
           v->parses == saved_parses && sb_view_height(v) == saved_height && sb_view_zoom(v) == 150);
    expected_widths(v, 13);
    context.mode = 0;
    assert(!sb_view_layout(v, 240));
    expected_widths(v, 13);
    sb_view_destroy(v);
    replaced_widths();
    minimum_widths();
    fractional_control_widths();
    puts("ch width tests passed");
    return 0;
}
