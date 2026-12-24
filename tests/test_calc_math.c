#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}

static void check(sb_view *v, const char *expr, int width, int height) {
    char html[2048];
    int n = snprintf(html, sizeof html,
        "<style>body{margin:0}main{width:240px;height:100px}"
        "div{--pad:calc(2 * 8px);width:17px;height:5px;background:red;"
        "width:%s;height:%s}</style><main><div></div></main>", expr, expr);
    assert(n > 0 && (size_t)n < sizeof html);
    assert(!sb_view_load_html(v, html, (size_t)n));
    for (int z = 1; z <= 2; ++z) {
        assert(!sb_view_set_zoom(v, 100 * z) && !sb_view_layout(v, 320 * z));
        int count = 0;
        for (size_t i = 0; i < v->layout.count; ++i) {
            const sb_command *cmd = &v->layout.commands[i];
            if (cmd->op != SB_FILL) continue;
            if (cmd->w != z * width || cmd->h != z * height)
                fprintf(stderr, "%s at %d%%: got %dx%d wanted %dx%d\n", expr, 100 * z,
                        cmd->w, cmd->h, z * width, z * height);
            assert(cmd->w == z * width && cmd->h == z * height);
            ++count;
        }
        assert(count == 1);
    }
}

int main(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v);
    check(v, "calc((100% - 16px) / 2)", 112, 42);
    check(v, "calc(25% + 2 * 8px)", 76, 41);
    check(v, "calc(100% - (3 + 1) * 6px)", 216, 76);
    check(v, "calc(100% - calc(10px + 5%))", 218, 85);
    check(v, "calc(.5 * (100% - 4px))", 118, 48);
    check(v, "calc(100% - 1in + 6pt)", 152, 12);
    check(v, "calc(100% - 10px - 40px)", 190, 50);
    check(v, "calc(100% - var(--pad))", 224, 84);
    check(v, "calc(100% - 2 * 10px + 1px)", 221, 81);
    check(v, "calc(100% - (10px - 50px))", 280, 140);
    check(v, "calc(10px + 1.5px * 2)", 13, 13);
    check(v, "calc(48px/2/3)", 8, 8);
    check(v, "calc(-2 * -3px)", 6, 6);
    check(v, "calc(32px / (1 + 3))", 8, 8);
    const char *invalid[] = {
        "calc(10px + 2)", "calc(3px * 2px)", "calc(20% * 20%)", "calc(5/5)",
        "calc(20px/0)", "calc(1px/2px)", "calc(1px +2px)", "calc(2px+ 1px)",
        "calc(2px + )", "calc(--5px)", "calc(+(5px))", "calc(3px * - 2)",
        "calc(1px ** 2)", "calc(2px + 3px) rem", "calc(10000px*10000*10000)",
        "calc(2px + ((3px)))junk", "calc(1px + (3px / 0))"
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i)
        check(v, invalid[i], 17, 5);
    char nested[512] = "calc(";
    for (int i = 0; i < 32; ++i) strcat(nested, "(");
    strcat(nested, "9px");
    for (int i = 0; i < 33; ++i) strcat(nested, ")");
    check(v, nested, 17, 5);
    char sum[512] = "calc(1px";
    for (int i = 0; i < 64; ++i) strcat(sum, " + 1px");
    strcat(sum, ")");
    check(v, sum, 17, 5);
    sb_view_destroy(v);
    puts("nested CSS calculations passed");
    return 0;
}
