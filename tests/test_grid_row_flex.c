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
static void run(const char *rows, int count, const int *content, const int *sizes) {
    char html[2048];
    int n = snprintf(html, sizeof html,
                     "<div id=g style='display:grid;width:20px;grid-template-columns:10px 10px;"
                     "grid-template-rows:%s;align-content:start;background:red'>",
                     rows);
    assert(n > 0 && (size_t)n < sizeof html);
    size_t used = (size_t)n;
    for (int i = 0; i < count; ++i) {
        n = snprintf(html + used, sizeof html - used,
                     "<div style='height:%dpx'></div><div id=n%d style='background:blue'></div>", content[i],
                     i);
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    assert(used + sizeof "</div>" <= sizeof html);
    strcpy(html + used, "</div>");
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        int y = 0;
        for (int i = 0; i < count; ++i) {
            char id[8];
            snprintf(id, sizeof id, "n%d", i);
            assert(fill(v, id)->y == y * z && fill(v, id)->h == sizes[i] * z);
            y += sizes[i];
        }
        assert(fill(v, "g")->h == y * z);
    }
    sb_view_destroy(v);
}
static void reverse_numbered_placement(void) {
    const char html[] =
        "<div id=g style='display:grid;width:10px;grid-template-columns:10px;"
        "grid-template-rows:auto minmax(min-content,1fr) 2fr;align-content:start;background:red'>"
        "<div id=c style='grid-column:1;grid-row:3;height:16px;background:green'></div>"
        "<div id=b style='grid-column:1;grid-row:2;height:12px;background:blue'></div>"
        "<div id=a style='grid-column:1;grid-row:1;height:8px;background:yellow'></div></div>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 200));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, z * 100));
        assert(fill(v, "g")->h == 44 * z && fill(v, "c")->y == 20 * z && fill(v, "b")->y == 8 * z &&
               fill(v, "a")->y == 0);
    }
    sb_view_destroy(v);
}
int main(void) {
    const int content[] = {8, 12, 16, 20};
    const int one[] = {8, 12, 24}, two[] = {16, 12, 16}, three[] = {8, 20, 16, 20};
    const int other_content[] = {12, 8}, other_sizes[] = {12, 24};
    run("auto 1fr 2fr", 3, content, one);
    run("1fr auto 1fr", 3, content, two);
    run("repeat(2,auto 1fr)", 4, content, three);
    run("minmax(min-content,1fr) 2fr", 2, other_content, other_sizes);
    reverse_numbered_placement();
    puts("auto and flexible rows geometry passed");
    return 0;
}
