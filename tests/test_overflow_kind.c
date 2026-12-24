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
static void column_minimum(void) {
    const char html[] =
        "<style>body{margin:0}.column{display:flex;flex-direction:column;height:50px}"
        ".first{height:100px;background:blue}i{display:block;height:100px}"
        "b{height:50px}.clip{overflow:clip}.hidden{overflow:hidden}</style>"
        "<div class=column><div class='first clip' id=c><i></i></div><b></b></div>"
        "<div class=column><div class='first hidden' id=h><i></i></div><b></b></div>";
    sb_view *view = sb_view_create(measure,NULL,NULL);
    assert(view && !sb_view_load_html(view,html,strlen(html)) && !sb_view_layout(view,200));
    int seen = 0;
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op != SB_FILL || c->color != 0x0000ff) continue;
        const char *id = view->doc.nodes[c->node].id;
        if (!strcmp(id,"c")) { assert(c->h == 100); seen |= 1; }
        if (!strcmp(id,"h")) { assert(c->h == 33); seen |= 2; }
    }
    assert(seen == 3);
    sb_view_destroy(view);
}
int main(void) {
    column_minimum();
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
