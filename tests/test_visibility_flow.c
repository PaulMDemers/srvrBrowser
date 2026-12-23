#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static size_t node_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing element");
    return 0;
}
static const sb_command *command(const sb_view *v, sb_op op, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == op && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    assert(!"missing command");
    return NULL;
}
static void selection_reflow(void) {
    const char *html = "<style>#new{visibility:hidden}"
        "@media (max-width:150px){#old{visibility:hidden}#new{visibility:visible}}</style>"
        "<p><span id=old>Same</span><span id=new>Same</span></p>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    const char *text = sb_view_text(v), *found = strstr(text, "Same");
    assert(found && !strcmp(text, "Same"));
    char before[128];
    assert(strlen(text) < sizeof before);
    strcpy(before, text);
    size_t offset = (size_t)(found - text), length = 0;
    assert(!sb_view_select(v, offset, offset + 4));
    const char *selected = sb_view_selection(v, &length);
    assert(selected && length == 4 && !memcmp(selected, "Same", 4));
    assert(!sb_view_layout(v, 100));
    assert(!strcmp(sb_view_text(v), before));
    selected = sb_view_selection(v, &length);
    assert(!selected || !length);
    assert(v->doc.nodes[node_id(v, "old")].style.invisible &&
           !v->doc.nodes[node_id(v, "new")].style.invisible);
    sb_view_destroy(v);
}
static void controls(void) {
    const char *html = "<input id=hidden type=checkbox style='visibility:hidden'>"
                       "<input id=shown type=checkbox>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 100));
    size_t hidden = node_id(v, "hidden"), shown = node_id(v, "shown");
    const sb_command *c = command(v, SB_CHECKBOX, shown);
    assert(c->x == 18 && c->w == 18 && c->h == 18);
    assert(!sb_view_target_at(v, 1, c->y + 1));
    assert(sb_view_target_at(v, c->x + 1, c->y + 1) == shown);
    assert(sb_view_focus_next(v, 0) == shown);
    assert(sb_view_focus(v, hidden) == -1);
    sb_view_destroy(v);
}
static void images(void) {
    const char *html = "<a href=hidden><img id=hidden style='width:10px;height:10px;visibility:hidden'></a>"
                       "<a href=shown><img id=shown style='width:10px;height:10px'></a>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    size_t hidden = node_id(v, "hidden"), shown = node_id(v, "shown");
    for (int i = 0; i < 2; ++i) {
        sb_node *image = &v->doc.nodes[i ? shown : hidden];
        image->pixels = sb_alloc(&v->doc.arena, 4 * sizeof *image->pixels);
        assert(image->pixels);
        for (int j = 0; j < 4; ++j) image->pixels[j] = 0x123456;
        image->image_width = image->image_height = 2;
    }
    assert(!sb_view_layout(v, 100));
    const sb_command *c = command(v, SB_IMAGE, shown);
    assert(c->x == 10 && c->w == 10 && c->h == 10 && c->link);
    assert(!sb_view_link_at(v, 1, c->y + 1));
    assert(sb_view_link_at(v, c->x + 1, c->y + 1) == c->link);
    sb_view_destroy(v);
}
static void hidden_text_whitespace(void) {
    static const struct { const char *html, *expected; } cases[] = {
        {"A <span style='visibility:hidden'>X</span> B", "A  B"},
        {"C<span style='visibility:hidden'> X </span>D", "CD"},
        {"E<span style='visibility:hidden'> </span> F", "EF"},
        {"G<div style='visibility:hidden'>TEST</div>H", "GH"},
        {"<div>ok</div><div style='visibility:hidden'>No</div>", "ok"},
        {"I<br style='visibility:hidden'>J", "IJ"},
        {"M<span style='visibility:hidden;white-space:pre'> \nX </span>N", "MN"},
        {"P<img src=missing alt=Fallback style='visibility:hidden'>Q", "PQ"}
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, cases[i].html, strlen(cases[i].html)) &&
               !sb_view_layout(v, 200));
        if (strcmp(sb_view_text(v), cases[i].expected))
            fprintf(stderr, "hidden text case %zu: expected '%s', got '%s'\n",
                    i, cases[i].expected, sb_view_text(v));
        assert(!strcmp(sb_view_text(v), cases[i].expected));
        sb_view_destroy(v);
    }
}
int main(void) {
    selection_reflow();
    controls();
    images();
    hidden_text_whitespace();
    puts("visibility selection, controls and images passed");
    return 0;
}
