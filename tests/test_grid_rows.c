#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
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
static void assert_one_fill(const sb_view *v, const char *id) {
    int count = 0;
    for (size_t n = 0; n < v->doc.count; ++n)
        if (!strcmp(v->doc.nodes[n].id, id))
            for (size_t i = 0; i < v->layout.count; ++i)
                if (v->layout.commands[i].node == n && v->layout.commands[i].op == SB_FILL)
                    ++count;
    assert(count == 1);
}
static void run(const char *rows, const char *sizing, const char *alignment, int column, int a_y, int a_h,
                int b_y, int b_h, int height) {
    char html[1024];
    int n = snprintf(
        html, sizeof html,
        "<div id=g style='display:grid;width:10px;%s;grid-template-columns:10px;grid-template-rows:%s;"
        "row-gap:10px;align-content:%s;grid-auto-flow:%s;background:red'>"
        "<div id=a style='background:blue'><div style='height:10px'></div></div>"
        "<div id=b style='background:green'><div style='height:20px'></div></div></div>",
        sizing, rows, alignment, column ? "column" : "row");
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert_one_fill(v, "a");
        assert_one_fill(v, "b");
        assert(fill(v, "g")->h == height * z && fill(v, "a")->y == a_y * z && fill(v, "a")->h == a_h * z &&
               fill(v, "b")->y == b_y * z && fill(v, "b")->h == b_h * z);
    }
    sb_view_destroy(v);
}
static void mixed_implicit(void) {
    const char html[] =
        "<div id=g style='display:grid;width:10px;grid-template-columns:10px;"
        "grid-template-rows:auto;grid-auto-rows:20px;row-gap:10px;align-content:start;background:red'>"
        "<div id=a style='background:blue'><div style='height:10px'></div></div>"
        "<div id=b style='background:green'></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "g")->h == 40 * z && fill(v, "a")->h == 10 * z && fill(v, "b")->y == 20 * z &&
               fill(v, "b")->h == 20 * z);
    }
    sb_view_destroy(v);
}
static void fit_content_text(void) {
    const int parents[] = {10, 30, 100};
    const int widths[] = {20, 30, 45};
    const int heights[] = {20, 20, 10};
    for (int i = 0; i < 3; ++i) {
        char html[768];
        int n = snprintf(html, sizeof html,
                         "<div style='width:%dpx'><div id=g style='display:grid;width:fit-content;"
                         "grid-template-columns:auto;grid-template-rows:auto;font-size:10px;line-height:10px;"
                         "background:red'><div id=a style='background:blue'>aaaa bbbb</div></div></div>",
                         parents[i]);
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            assert_one_fill(v, "a");
            assert(fill(v, "g")->w == widths[i] * z && fill(v, "g")->h == heights[i] * z &&
                   fill(v, "a")->w == widths[i] * z && fill(v, "a")->h == heights[i] * z);
        }
        sb_view_destroy(v);
    }
}
static void percentage_height_after_auto_row_measurement(void) {
    for (int variant = 0; variant < 3; ++variant) {
        char html[1024];
        int n = snprintf(
            html, sizeof html,
            "<div id=g style='display:grid;grid-template-columns:32px 32px;"
            "grid-template-rows:auto 12px;align-content:start;%sbackground:red'>"
            "<div style='height:12px'></div><div id=a style='height:50%%;%sbackground:blue'></div>"
            "<div style='height:8px'></div><div id=b style='height:50%%;%sbackground:green'></div></div>",
            variant == 1 ? "min-height:40px;" : "", variant == 2 ? "align-self:end;" : "",
            variant == 2 ? "align-self:end;" : "");
        assert(n > 0 && (size_t)n < sizeof html);
        sb_view *v = sb_view_create(measure, NULL, NULL);
        assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
        for (int z = 1; z <= 2; ++z) {
            assert(!sb_view_set_zoom(v, z * 100));
            assert_one_fill(v, "a");
            assert_one_fill(v, "b");
            assert(fill(v, "g")->h == (variant == 1 ? 40 : 24) * z &&
                   fill(v, "a")->y == (variant == 2 ? 6 : 0) * z && fill(v, "a")->h == 6 * z &&
                   fill(v, "b")->y == (variant == 2 ? 18 : 12) * z && fill(v, "b")->h == 6 * z);
        }
        sb_view_destroy(v);
    }
}
int main(void) {
    for (int flow = 0; flow < 2; ++flow) {
        run("auto auto", "", "start", flow, 0, 10, 20, 20, 40);
        run("repeat(2,auto)", "height:100px", "start", flow, 0, 10, 20, 20, 100);
        run("auto auto", "height:100px", "stretch", flow, 0, 40, 50, 50, 100);
        run("auto auto", "height:100px", "center", flow, 30, 10, 50, 20, 100);
        run("auto auto", "min-height:100px", "stretch", flow, 0, 40, 50, 50, 100);
        run("auto 20px", "height:100px", "stretch", flow, 0, 70, 80, 20, 100);
        run("auto 1fr", "height:100px", "stretch", flow, 0, 10, 20, 80, 100);
    }
    mixed_implicit();
    fit_content_text();
    percentage_height_after_auto_row_measurement();
    puts("explicit auto rows geometry passed");
    return 0;
}
