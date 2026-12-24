#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static void color(sb_view *v, const char *id, uint32_t expected) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) {
            uint32_t actual = v->doc.nodes[i].style.color;
            if (actual != expected)
                fprintf(stderr, "%s: got #%06x expected #%06x\n", id, actual, expected);
            assert(actual == expected);
            return;
        }
    assert(!"missing node");
}
static void depth_limit(void) {
    char html[4096];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>div{");
    for (int i = 0; i < 39; ++i) {
        int n = snprintf(html + used, sizeof html - used, "--p%d:var(--p%d);", i, i + 1);
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    int n = snprintf(html + used, sizeof html - used, "--p39:red;color:var(--p0)}</style><div></div>");
    assert(n > 0 && (size_t)n < sizeof html - used);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view);
    int status = sb_view_load_html(view, html, strlen(html));
    if (!status)
        status = sb_view_layout(view, 320);
    assert(status && !strcmp(sb_view_error(view), "CSS variable depth limit exceeded"));
    sb_view_destroy(view);
}
int main(void) {
    const char html[] =
        "<style>body{color:black}"
        "#unused{--a:var(--ok,var(--a));--ok:red;color:var(--a,purple)}"
        "#unusedReverse{--ok:red;--a:var(--ok,var(--a));color:var(--a,purple)}"
        "#cycle{--a:var(--b);--b:var(--a);color:var(--a,purple)}"
        "#cycleReverse{--b:var(--a);--a:var(--b);color:var(--a,purple)}"
        "#internal{--a:var(--b,red);--b:var(--a,blue);color:var(--a,purple)}"
        "#external{--a:var(--b);--b:var(--a);--c:var(--a,green);color:var(--c,purple)}"
        "#selfFallback{--a:var(--missing,var(--a,green));color:var(--a,purple)}"
        "#overlap{--a:var(--b,var(--c));--b:var(--a);--c:var(--b,red);color:var(--c,purple)}"
        "#overlapReverse{--c:var(--b,red);--b:var(--a);--a:var(--b,var(--c));color:var(--c,purple)}"
        "#invalid{color:blue;--a:var(--b);--b:var(--a);color:var(--a)}"
        "#mutate{--a:var(--ok,var(--a));--ok:red;color:var(--a,purple)}"
        "#mutate.active{--ok:initial}"
        "</style><div id=unused></div><div id=unusedReverse></div><div id=cycle></div><div id=cycleReverse></div>"
        "<div id=internal></div><div id=external></div><div id=selfFallback></div><div id=overlap></div>"
        "<div id=overlapReverse></div><div id=invalid></div><div id=mutate></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    color(view, "unused", 0xff0000);
    color(view, "unusedReverse", 0xff0000);
    color(view, "cycle", 0x800080);
    color(view, "cycleReverse", 0x800080);
    color(view, "internal", 0x800080);
    color(view, "external", 0x008000);
    color(view, "selfFallback", 0x800080);
    color(view, "overlap", 0xff0000);
    color(view, "overlapReverse", 0xff0000);
    color(view, "invalid", 0);
    color(view, "mutate", 0xff0000);
    size_t mutate = 0;
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, "mutate"))
            mutate = i;
    assert(mutate && !sb_document_update(view, mutate, "active", NULL));
    color(view, "mutate", 0x800080);
    assert(!sb_document_update(view, mutate, "", NULL));
    color(view, "mutate", 0xff0000);
    sb_view_destroy(view);
    depth_limit();
    puts("custom property active cycles passed");
}
