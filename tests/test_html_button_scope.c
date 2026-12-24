#include "core/internal.h"
#include <assert.h>
#include <string.h>

static size_t id(const sb_document *doc, const char *name) {
    for (size_t i = 0; i < doc->count; ++i)
        if (doc->nodes[i].id && !strcmp(doc->nodes[i].id, name)) return i;
    assert(!"missing id"); return 0;
}
static size_t text(const sb_document *doc, size_t node, const char *value) {
    assert(node && !doc->nodes[node].tag && !strcmp(doc->nodes[node].text, value));
    return doc->nodes[node].next;
}
static void nested(void) {
    const char html[] = "<!doctype html><div id=root><button id=a>A<span id=s>B<button id=b>C</button>D</span><button id=c>E</button>F</button><p id=end>G</p></div>";
    sb_view view = {0}; sb_document doc = {0}; doc.arena.view = &view; view.limits = sb_default_limits();
    assert(!sb_parse(&doc, (const unsigned char *)html, strlen(html)));
    size_t root=id(&doc,"root"), a=id(&doc,"a"), s=id(&doc,"s"), b=id(&doc,"b"), c=id(&doc,"c"), end=id(&doc,"end");
    assert(doc.nodes[a].parent == root && doc.nodes[s].parent == a && doc.nodes[b].parent == root && doc.nodes[c].parent == root && doc.nodes[end].parent == root);
    assert(doc.nodes[root].first == a && text(&doc, doc.nodes[a].first, "A") == s);
    assert(!text(&doc, doc.nodes[s].first, "B"));
    assert(doc.nodes[a].next == b && !text(&doc, doc.nodes[b].first, "C"));
    assert(text(&doc, doc.nodes[b].next, "D") == c && !text(&doc, doc.nodes[c].first, "E"));
    assert(text(&doc, doc.nodes[c].next, "F") == end && !text(&doc, doc.nodes[end].first, "G"));
    sb_release(&doc.arena);
}
static void boundary(void) {
    const char html[] = "<!doctype html><div id=root><button id=a>A<object id=o><span id=s>B<button id=b>C</button>D</span></object>E</button><button id=c>F</button></div>";
    sb_view view = {0}; sb_document doc = {0}; doc.arena.view = &view; view.limits = sb_default_limits();
    assert(!sb_parse(&doc, (const unsigned char *)html, strlen(html)));
    size_t root=id(&doc,"root"), a=id(&doc,"a"), o=id(&doc,"o"), s=id(&doc,"s"), b=id(&doc,"b"), c=id(&doc,"c");
    assert(doc.nodes[a].parent == root && doc.nodes[o].parent == a && doc.nodes[s].parent == o && doc.nodes[b].parent == s && doc.nodes[c].parent == root);
    assert(text(&doc, doc.nodes[a].first, "A") == o && !strcmp(doc.nodes[doc.nodes[o].next].text, "E"));
    assert(text(&doc, doc.nodes[s].first, "B") == b && !text(&doc, doc.nodes[b].next, "D"));
    assert(doc.nodes[a].next == c && !text(&doc, doc.nodes[c].first, "F"));
    sb_release(&doc.arena);
}
int main(void) { nested(); boundary(); return 0; }
