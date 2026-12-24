#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}

static const sb_command *fill(const sb_view *view, uint32_t color) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *command = &view->layout.commands[i];
        if (command->op == SB_FILL && command->color == color) return command;
    }
    assert(!"missing fill");
    return NULL;
}

static void check(const char *name, const char *item, int child_width,
                  const char *alignment, int x, int width, int height) {
    char html[1024];
    int length = snprintf(html, sizeof html,
        "<!doctype html><style>body{margin:0}</style>"
        "<div style='display:flex;flex-direction:column;width:200px;height:120px;%s'>"
        "<div style='aspect-ratio:1/2;background:green;%s'>"
        "<div style='width:%dpx'></div></div>"
        "<div style='flex:1 0 60px;background:blue'></div></div>",
        alignment, item, child_width);
    assert(length > 0 && (size_t)length < sizeof html);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, (size_t)length));
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(view, zoom * 100));
        assert(!sb_view_layout(view, zoom * 600));
        const sb_command *a = fill(view, 0x008000), *b = fill(view, 0x0000ff);
        assert(a->x == x * zoom && a->y == 0 && a->w == width * zoom && a->h == height * zoom);
        int sibling_height = height > 60 ? 60 : 120 - height;
        assert(b->y == height * zoom && b->h == sibling_height * zoom);
    }
    sb_view_destroy(view);
    printf("%s passed at both zooms\n", name);
}

/* Flexbox 9.2 ignores the main-size minimum when resolving the flex
 * basis, including during fit-content cross-size measurement. Chrome 159
 * instead transfers that minimum through the ratio in these cases. */
int main(void) {
    check("unclamped auto flex base", "min-height:40px;max-width:80px;flex:1 0 auto", 10,
          "align-items:flex-end", 180, 20, 40);
    check("start alignment", "min-height:40px;max-width:80px;flex:1 0 auto", 10,
          "align-items:flex-start", 0, 20, 40);
    check("zero minimum", "min-height:0;max-width:80px;flex:1 0 auto", 10,
          "align-items:flex-end", 180, 20, 40);
    check("explicit flex basis", "min-height:40px;max-width:80px;flex:1 0 20px", 10,
          "align-items:flex-end", 180, 20, 40);
    check("cross-size cap", "min-height:40px;max-width:10px;flex:1 0 auto", 10,
          "align-items:flex-end", 190, 10, 40);
    check("overflow hidden", "min-height:40px;max-width:80px;flex:1 0 auto;overflow:hidden", 10,
          "align-items:flex-end", 180, 20, 40);
    check("larger child", "min-height:40px;max-width:80px;flex:1 0 auto", 70,
          "align-items:flex-end", 130, 70, 140);
    return 0;
}
