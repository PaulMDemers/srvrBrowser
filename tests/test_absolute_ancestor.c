#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
}
static sb_view *page(const char *html) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 320));
    return v;
}
static const sb_command *fill(sb_view *v, const char *id) {
    for (size_t n = 0; n < v->doc.count; ++n)
        if (!strcmp(v->doc.nodes[n].id, id))
            for (size_t i = 0; i < v->layout.count; ++i)
                if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
                    return &v->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void hit(sb_view *v, int x, int y, const char *href) {
    size_t node = sb_view_link_at(v, x, y);
    assert(node && !strcmp(sb_view_link_href(v, node), href));
}
static void basic(void) {
    const char html[] =
        "<style>body{margin:0}.outer{position:relative;margin-left:20px;width:200px;"
        "height:100px;padding:10px;border:2px solid black}.wrapper{margin-left:30px;"
        "width:100px;height:50px;padding:5px}.positioned{position:relative}"
        "a{display:block;position:absolute;left:10%;top:20%;width:20px;height:10px;"
        "background:green}</style><div class=outer><div class=wrapper><a id=a href=x></a>"
        "</div></div><div class=outer><div class='wrapper positioned'><a id=b href=y></a></div></div>";
    sb_view *v = page(html);
    const sb_command *a = fill(v, "a"), *b = fill(v, "b");
    assert(a->x == 44 && a->y == 26 && a->w == 20 && a->h == 10);
    assert(b->x == 73 && b->y == 148 && b->w == 20 && b->h == 10);
    hit(v, 45, 27, "x"); hit(v, 74, 149, "y");
    sb_view_destroy(v);
}
static void delayed(void) {
    const char html[] =
        "<style>body{margin:0}.outer{position:relative;margin-left:20px;width:200px;"
        "padding:10px;border:2px solid black}.wrapper{margin-left:30px;width:100px;"
        "height:50px;padding:5px}a{display:block;position:absolute;left:10%;top:20%;"
        "width:50%;height:50%;background:green}</style><div class=outer><div class=wrapper>"
        "<a id=a href=x></a></div><div style='height:20px'></div></div>";
    sb_view *v = page(html);
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        const sb_command *a = fill(v, "a");
        assert(a->x == 44*z && a->y == 22*z && a->w == 110*z && a->h == 50*z);
        hit(v, 45*z, 23*z, "x");
    }
    sb_view_destroy(v);
}
static void clip_and_stack(void) {
    for (int percent = 0; percent < 2; ++percent) {
        char html[2048];
        int n = snprintf(html, sizeof html,
            "<style>body{margin:0}.outer{position:relative;margin-left:20px;width:200px;"
            "height:100px;padding:10px;border:2px solid black;overflow:hidden}"
            ".wrapper{margin-left:30px;width:100px;height:50px;padding:5px;overflow:hidden}"
            "a{display:block;position:absolute;left:10%%;top:20%%;width:50%%;height:%s;"
            "background:green;z-index:2}.cover{position:absolute;left:10%%;top:20%%;"
            "width:20px;height:10px;background:red;z-index:1}</style><div class=outer>"
            "<div class=wrapper><a id=a href=x></a></div><a class=cover href=cover></a></div>",
            percent ? "50%" : "10px");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = page(html);
        const sb_command *a = fill(v, "a");
        assert(a->x == 44 && a->y == 26 && a->w == 110 && a->h == (percent ? 60 : 10));
        hit(v, 45, 27, "x"); assert(!sb_view_link_at(v, 10, 27));
        sb_view_destroy(v);
    }
}
static void containing_clip(void) {
    const char html[] =
        "<style>body{margin:0}.outer{position:relative;width:100px;height:50px;overflow:hidden}"
        ".wrapper{overflow:hidden;width:10px;height:10px}.inner{overflow:hidden;width:5px;height:5px}"
        "a{display:block;position:absolute;left:90%;top:0;width:30px;height:10px;background:green}"
        "</style><div class=outer><div class=wrapper><div class=inner><a id=a href=x></a></div></div></div>";
    sb_view *v = page(html); const sb_command *a = fill(v, "a");
    assert(a->x == 90 && a->y == 0 && a->w == 30 && a->h == 10);
    hit(v, 95, 5, "x"); assert(!sb_view_link_at(v, 105, 5)); sb_view_destroy(v);
}
static void static_position(void) {
    const char html[] =
        "<style>body{margin:0}.outer{position:relative;margin-left:20px;width:200px;"
        "height:100px;padding:10px;border:2px solid black}.wrapper{margin-left:30px;"
        "width:100px;height:50px;padding:5px}a{display:block;position:absolute;width:20px;"
        "height:10px;background:green}</style><div class=outer><div class=wrapper>"
        "<a id=a href=x></a></div></div>";
    sb_view *v = page(html); const sb_command *a = fill(v, "a");
    assert(a->x == 67 && a->y == 17 && a->w == 20 && a->h == 10);
    hit(v, 68, 18, "x"); sb_view_destroy(v);
}
int main(void) {
    basic(); delayed(); clip_and_stack(); containing_clip(); static_position();
    return 0;
}
