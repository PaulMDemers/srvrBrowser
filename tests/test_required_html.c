#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t by_id(const sb_document *doc, const char *id) {
    for (size_t i = 0; i < doc->count; ++i)
        if (!strcmp(doc->nodes[i].id, id)) return i;
    assert(!"node missing");
    return 0;
}

int main(void) {
    const char html[] =
        "<form id=f NOVALIDATE='false' novalidate>"
        "<input id=t required='' REQUIRED=false READONLY='false' readonly name=text>"
        "<input id=c type=checkbox required readonly disabled>"
        "<input id=unsupported type=password required>"
        "<select id=s required='no' readonly><option value=''>Choose</option>"
        "<option value=ok>OK</option></select>"
        "<button id=b formnovalidate='false' FORMNOVALIDATE>Send</button>"
        "<input id=i type=submit formnovalidate>"
        "<button id=ordinary>Normal</button>"
        "<input id=external form=f required>"
        "<button id=override formaction='/other' formnovalidate>Other</button>"
        "</form><form id=plain><input id=optional><select id=optional_select>"
        "<option>First</option></select><button id=plain_button>Go</button></form>";
    sb_view view = {0};
    view.limits = sb_default_limits();
    sb_document doc = {.arena.view = &view};
    assert(!sb_parse(&doc, (const unsigned char *)html, strlen(html)));
    size_t form = by_id(&doc, "f"), plain = by_id(&doc, "plain");
    const sb_node *t = &doc.nodes[by_id(&doc, "t")];
    const sb_node *c = &doc.nodes[by_id(&doc, "c")];
    const sb_node *unsupported = &doc.nodes[by_id(&doc, "unsupported")];
    const sb_node *s = &doc.nodes[by_id(&doc, "s")];
    const sb_node *b = &doc.nodes[by_id(&doc, "b")];
    const sb_node *i = &doc.nodes[by_id(&doc, "i")];
    const sb_node *ordinary = &doc.nodes[by_id(&doc, "ordinary")];
    const sb_node *external = &doc.nodes[by_id(&doc, "external")];
    const sb_node *override = &doc.nodes[by_id(&doc, "override")];
    assert(doc.nodes[form].novalidate && !doc.nodes[plain].novalidate);
    assert(t->readonly && c->readonly && !s->readonly && !b->readonly);
    assert(t->required && t->field && t->form == form && !t->novalidate);
    assert(c->required && c->checkbox && c->disabled && c->form == form);
    assert(unsupported->required && !unsupported->field && !unsupported->checkbox);
    assert(s->required && s->choice && s->form == form);
    assert(s->choice->count == 2 && !strcmp(s->choice->options[0].value, ""));
    assert(b->button && b->novalidate && b->form == form);
    assert(i->button && i->novalidate && i->form == form);
    assert(ordinary->button && !ordinary->novalidate);
    assert(external->required && external->form_override);
    assert(override->button && override->novalidate && override->form_override);
    assert(!doc.nodes[by_id(&doc, "optional")].required);
    assert(!doc.nodes[by_id(&doc, "optional")].readonly);
    assert(!doc.nodes[by_id(&doc, "optional_select")].required);
    assert(!doc.nodes[by_id(&doc, "plain_button")].novalidate);
    sb_release(&doc.arena);
    assert(!view.used);
    puts("required attribute parser checks passed");
    return 0;
}
