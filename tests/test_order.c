#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i) if (!strcmp(v->doc.nodes[i].id, id)) return i;
    assert(!"missing id"); return 0;
}
static const sb_command *fill(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].op == SB_FILL && v->layout.commands[i].node == node)
            return &v->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void case_order(const char *container, const int x[4], const int y[4]) {
    char html[1024];
    int n = snprintf(html, sizeof html,
        "<style>.box{%s;width:40px;height:40px}.item{display:block;width:20px;height:20px;"
        "background:#aaccee}#a{order:2}#b,#c{order:-1}</style>"
        "<div class=box><a class=item id=a href='#a'>A</a><a class=item id=b href='#b'>B</a>"
        "<a class=item id=c href='#c'>C</a><a class=item id=d href='#d'>D</a></div>", container);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n) && !sb_view_layout(v, 100));
    const char *ids[] = {"a", "b", "c", "d"};
    for (int i = 0; i < 4; ++i) {
        size_t id = by_id(v, ids[i]); const sb_command *c = fill(v, id);
        assert(c->x == x[i] && c->y == y[i] && c->w == 20 && c->h == 20);
        assert(sb_view_link_at(v, c->x + 1, c->y + 1) == id);
        assert(sb_view_focus_next(v, 0) == id);
    }
    assert(!strcmp(sb_view_text(v), "A\nB\nC\nD") && !sb_view_select(v, 0, 7));
    size_t length; const char *selection = sb_view_selection(v, &length);
    assert(selection && length == 7 && !memcmp(selection, "A\nB\nC\nD", 7));
    sb_view_destroy(v);
}
static void nested_reflow_selection(void) {
    const char *html = "<style>.outer{display:flex;flex-direction:column;width:100px}"
        ".group{display:grid;width:100px;height:40px;grid-template-columns:100px;"
        "grid-template-rows:20px 20px}#a{order:1}#a1{order:1}#a2{order:-1;"
        "height:20px;overflow:hidden;line-height:20px}#b2{order:-1}"
        "@media(max-width:100px){#a{order:-1}#b{order:1}}</style>"
        "<div class=outer><div id=a class=group>"
        "<div id=a1><span>echo </span><span>sun</span></div>"
        "<div id=a2><span>echo</span><br><span>secret</span></div></div>"
        "<div id=b class=group><div><span>echo </span><span>moon</span></div>"
        "<div id=b2><span>echo </span><span>star</span></div></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    const char *logical = "echo sun\necho\nsecret\necho moon\necho star";
    assert(!strcmp(sb_view_text(v), logical));
    size_t sun = (size_t)(strstr(logical, "sun") - logical);
    size_t secret = (size_t)(strstr(logical, "secret") - logical);
    size_t moon = (size_t)(strstr(logical, "echo moon") - logical);
    size_t star = (size_t)(strstr(logical, "echo star") - logical);
    assert(sb_view_text_y(v, sun) == 60 && sb_view_text_y(v, secret) == -1 &&
           sb_view_text_y(v, moon) == 20 && sb_view_text_y(v, star) == 0);
    assert(!sb_view_select(v, 0, 0) && sb_view_find(v, "echo", 0) == 1 && v->anchor == 0);
    assert(sb_view_selection_y(v) == 60 && !sb_view_find(v, "secret", 0));
    assert(sb_view_find(v, "echo moon", 0) && v->anchor == moon && sb_view_selection_y(v) == 20);
    assert(!sb_view_layout(v, 100));
    assert(!strcmp(sb_view_text(v), logical) && v->anchor == moon && v->focus == moon + 9);
    assert(sb_view_selection_y(v) == 60 && sb_view_text_y(v, sun) == 20 &&
           sb_view_text_y(v, secret) == -1 && sb_view_text_y(v, star) == 40);
    size_t length; const char *selected = sb_view_selection(v, &length);
    assert(selected && length == 9 && !memcmp(selected, "echo moon", 9));
    assert(!sb_view_find(v, "secret", 0));
    sb_view_destroy(v);
}
int main(void) {
    const int row_x[] = {20,0,20,0}, row_y[] = {20,0,0,20};
    const int rev_x[] = {0,20,0,20}, rev_y[] = {20,0,0,20};
    const int col_x[] = {20,0,0,20}, col_y[] = {20,0,20,0};
    const int crev_x[] = {20,0,0,20}, crev_y[] = {0,20,0,20};
    case_order("display:flex;flex-wrap:wrap", row_x, row_y);
    case_order("display:flex;flex-wrap:wrap;flex-direction:row-reverse", rev_x, rev_y);
    case_order("display:flex;flex-wrap:wrap;flex-direction:column", col_x, col_y);
    case_order("display:flex;flex-wrap:wrap;flex-direction:column-reverse", crev_x, crev_y);
    case_order("display:grid;grid-template-columns:20px 20px;grid-template-rows:20px 20px", row_x, row_y);
    nested_reflow_selection();
    puts("order geometry and source traversal passed");
    return 0;
}
