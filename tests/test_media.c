#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"node not found");
    return 0;
}
int main(void) {
    const char *html = "<style>#other{display:none} #panel{color:#112233}"
                       "@media (max-width: 200px){#link{display:none} #other{display:inline}"
                       "#panel{color:#aabbcc}}"
                       "@media (min-width: 201px){#panel{font-size:24px}}</style>"
                       "<a id=link href='#target'>same</a><span id=other>same</span>"
                       "<p id=panel>panel</p>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    size_t link, other, panel, used, count, focused;
    sb_command *commands;
    unsigned parses, reflows;
    sb_limits original_limits;
    assert(v && !sb_view_load_html(v, html, strlen(html)));
    assert(v->doc.has_media);
    link = by_id(v, "link");
    other = by_id(v, "other");
    panel = by_id(v, "panel");
    assert(v->doc.nodes[link].style.display == SB_INLINE);
    assert(v->doc.nodes[other].style.display == SB_NONE);
    parses = v->parses;
    assert(!sb_view_layout(v, 201));
    assert(v->doc.nodes[link].style.display == SB_INLINE);
    assert(v->doc.nodes[other].style.display == SB_NONE);
    assert(v->doc.nodes[panel].style.color == 0x112233);
    assert(v->doc.nodes[panel].style.font_size == 24);
    assert(sb_view_focus_link(v, link) == 0 && !sb_view_select(v, 0, 4));
    commands = v->layout.commands;
    used = v->used;
    count = v->layout.count;
    focused = v->focused;
    reflows = v->reflows;
    original_limits = v->limits;
    /* A stylesheet failure occurs before layout and must also roll back. */
    v->limits.rules = 0;
    assert(sb_view_layout(v, 200) == -1);
    assert(strstr(sb_view_error(v), "rule limit"));
    assert(v->layout.commands == commands && v->layout.width == 201 && sb_view_zoom(v) == 100);
    assert(v->layout.count == count && v->used == used && v->reflows == reflows);
    assert(v->doc.nodes[link].style.display == SB_INLINE &&
           v->doc.nodes[other].style.display == SB_NONE);
    assert(v->doc.nodes[panel].style.color == 0x112233 && v->focused == focused);
    assert(v->anchor == 0 && v->focus == 4 && v->parses == parses);
    v->limits = original_limits;
    v->limits.commands = 0;
    assert(sb_view_set_zoom(v, 150) == -1);
    assert(v->layout.commands == commands && v->layout.width == 201 && sb_view_zoom(v) == 100);
    assert(v->layout.count == count && v->used == used && v->reflows == reflows);
    assert(v->doc.nodes[link].style.display == SB_INLINE &&
           v->doc.nodes[other].style.display == SB_NONE);
    assert(v->doc.nodes[panel].style.color == 0x112233 && v->focused == focused);
    assert(v->anchor == 0 && v->focus == 4 && v->parses == parses);
    v->limits = original_limits;
    assert(!sb_view_layout(v, 200));
    assert(v->doc.nodes[link].style.display == SB_NONE &&
           v->doc.nodes[other].style.display == SB_INLINE);
    assert(v->doc.nodes[panel].style.color == 0xaabbcc);
    assert(!strcmp(sb_view_text(v), "same\npanel"));
    assert(!v->focused && v->anchor == v->focus);
    assert(v->parses == parses);
    assert(!sb_view_layout(v, 201));
    assert(v->doc.nodes[link].style.display == SB_INLINE &&
           v->doc.nodes[other].style.display == SB_NONE);
    assert(v->parses == parses);
    /* Compare the rational CSS width before rounding: 301/1.5 > 200,
     * whereas 300/1.5 equals the inclusive max-width boundary. */
    assert(!sb_view_layout(v, 301));
    assert(!sb_view_set_zoom(v, 150));
    assert(v->doc.nodes[panel].style.color == 0x112233);
    assert(!sb_view_layout(v, 300));
    assert(v->doc.nodes[panel].style.color == 0xaabbcc);
    assert(v->parses == parses);
    /* Replacement uses the already active width and zoom at commit. */
    {
        const char *replacement = "<style>@media (max-width:200px){p{color:#abcdef}}</style>"
                                  "<p id=new>replacement</p>";
        assert(!sb_view_load_html(v, replacement, strlen(replacement)));
        assert(v->doc.nodes[by_id(v, "new")].style.color == 0xabcdef);
        assert(v->parses == parses + 1);
        assert(!sb_view_layout(v, 301));
        assert(v->doc.nodes[by_id(v, "new")].style.color == 0);
    }
    sb_view_destroy(v);
    puts("media reflow checks passed");
    return 0;
}
