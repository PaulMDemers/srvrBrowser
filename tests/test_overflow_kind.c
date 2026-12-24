#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context; return (sb_metrics){(int)strlen(text) * size / 2, size, 0};
}
static const sb_style *style(const sb_view *view, const char *id) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, id)) return &view->doc.nodes[i].style;
    assert(!"missing node"); return NULL;
}
int main(void) {
    const char html[] =
        "<div id=hidden style='overflow:hidden'><div id=hidden_child style='overflow:inherit'></div></div>"
        "<div id=clip style='overflow:clip'><div id=clip_child style='overflow:inherit'></div>"
        "<div id=initial style='overflow:initial'></div></div>"
        "<div id=auto style='overflow:auto'><div id=auto_child style='overflow:inherit'></div></div>"
        "<div id=scroll style='--o:scroll;overflow:var(--o)'></div>"
        "<div id=visible style='overflow:visible'></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 200));
    const sb_style *hidden = style(view,"hidden"), *hidden_child = style(view,"hidden_child");
    const sb_style *clip = style(view,"clip"), *clip_child = style(view,"clip_child");
    const sb_style *initial = style(view,"initial"), *visible = style(view,"visible");
    assert(hidden->clip_overflow && !hidden->overflow_clip_only &&
           hidden_child->clip_overflow && !hidden_child->overflow_clip_only);
    assert(clip->clip_overflow && clip->overflow_clip_only &&
           clip_child->clip_overflow && clip_child->overflow_clip_only);
    assert(!initial->clip_overflow && !initial->overflow_clip_only &&
           !visible->clip_overflow && !visible->overflow_clip_only);
    assert(style(view,"auto")->clip_overflow && !style(view,"auto")->overflow_clip_only);
    assert(style(view,"auto_child")->clip_overflow && !style(view,"auto_child")->overflow_clip_only);
    assert(style(view,"scroll")->clip_overflow && !style(view,"scroll")->overflow_clip_only);
    sb_view_destroy(view);
    puts("overflow kinds and inheritance passed"); return 0;
}
