#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static const sb_command *fill(const sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill"); return NULL;
}
static void check(const char *width, const char *content, int viewport, int expected) {
    char html[1024];
    snprintf(html, sizeof html, "<style>body{margin:0}</style><div id=g style='width:%s;background:red'>%s</div>", width, content);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, viewport));
    int got = fill(view, "g")->w;
    if (got != expected) fprintf(stderr, "%s / %s: got %d expected %d\n", width, content, got, expected);
    assert(got == expected);
    sb_view_destroy(view);
}
int main(void) {
    check("min-content", "aa <span>bbb</span> cc", 320, 15);
    check("max-content", "aa <span>bbb</span> cc", 320, 45);
    check("min-content", "ab<span>cd</span>e", 320, 25);
    check("max-content", "ab<span>cd</span>e", 320, 25);
    check("max-content", "  aa <span>  bb  </span> cc  ", 320, 40);
    check("max-content", "a<span>b<span>c</span>d</span>e", 320, 25);
    check("fit-content", "aa <span>bbb</span> cc", 25, 25);
    check("fit-content", "aa <span>bbb</span> cc", 10, 15);
    puts("inline intrinsic widths passed"); return 0;
}
