#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size, size, 0};
}
static const sb_command *fill(sb_view *v, const char *id) {
    for (size_t n = 0; n < v->doc.count; ++n)
        if (!strcmp(v->doc.nodes[n].id, id))
            for (size_t i = 0; i < v->layout.count; ++i)
                if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
                    return &v->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void mixed(int width, int reverse, const int *sizes) {
    char html[2048];
    int n = snprintf(
        html, sizeof html,
        "<div id=g style='display:grid;width:%dpx;grid-template-columns:40px minmax(min-content,1fr) auto "
        "minmax(20px,2fr);grid-template-rows:10px;font-size:10px;line-height:10px;background:red'>",
        width);
    assert(n > 0 && (size_t)n < sizeof html);
    size_t used = (size_t)n;
    for (int i = 0; i < 4; ++i) {
        int col = reverse ? 3 - i : i;
        const char *child = col == 1   ? "<div style='width:100px'></div>"
                            : col == 2 ? "XXXXXXXXXX XXXXXXXXX"
                                       : "";
        n = snprintf(html + used, sizeof html - used,
                     "<div id=n%d style='grid-column:%d;grid-row:1;background:red'>%s</div>", col, col + 1,
                     child);
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    assert(used + sizeof "</div>" <= sizeof html);
    strcpy(html + used, "</div>");
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 500));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        int x = 0;
        for (int i = 0; i < 4; ++i) {
            char id[8];
            snprintf(id, sizeof id, "n%d", i);
            assert(fill(v, id)->x == x * z && fill(v, id)->w == sizes[i] * z);
            x += sizes[i];
        }
        assert(fill(v, "g")->w == width * z);
    }
    sb_view_destroy(v);
}
static void pair(const char *tracks, int width, int child_width, int first, int second) {
    char html[768];
    int n = snprintf(html, sizeof html,
                     "<div style='display:grid;width:%dpx;grid-template-columns:%s;grid-template-rows:10px'>"
                     "<div id=a style='background:red'><div style='width:%dpx'></div></div>"
                     "<div id=b style='background:blue'></div></div>",
                     width, tracks, child_width);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 500));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "a")->w == first * z && fill(v, "b")->x == first * z && fill(v, "b")->w == second * z);
    }
    sb_view_destroy(v);
}
static void text_minimum_does_not_take_auto_growth(void) {
    const char html[] =
        "<div style='display:grid;width:100px;grid-template-columns:minmax(min-content,1fr) auto;"
        "grid-template-rows:10px;font-size:10px;line-height:10px'><div id=a style='background:red'>aaa "
        "aaa</div>"
        "<div id=b style='background:blue'>aa aa</div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 500));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "a")->w == 50 * z && fill(v, "b")->x == 50 * z && fill(v, "b")->w == 50 * z);
    }
    sb_view_destroy(v);
}
int main(void) {
    const int a[] = {40, 100, 100, 20}, b[] = {40, 100, 200, 40}, c[] = {40, 100, 200, 60};
    for (int reverse = 0; reverse < 2; ++reverse) {
        mixed(220, reverse, a);
        mixed(380, reverse, b);
        mixed(400, reverse, c);
    }
    pair("minmax(min-content,.5fr) minmax(18px,2fr)", 220, 200, 200, 20);
    pair("minmax(0px,1fr) minmax(0px,2fr)", 120, 200, 40, 80);
    text_minimum_does_not_take_auto_growth();
    puts("min-content flexible columns geometry passed");
    return 0;
}
