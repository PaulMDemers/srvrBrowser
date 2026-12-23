#include "core/internal.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const sb_node *node(const sb_document *doc, const char *id) {
    for (size_t i = 0; i < doc->count; ++i)
        if (!strcmp(doc->nodes[i].id, id)) return &doc->nodes[i];
    assert(!"node missing");
    return NULL;
}
int main(void) {
    const char html[] =
        "<ol id=a reversed='false' REVERSED start=' &#43;0012tail' start=9>"
        "<li id=min value='-2147483648!'>Min</li>"
        "<li id=max value='+2147483647rest'>Max</li>"
        "<li id=zero value='-0'>Zero</li>"
        "<li id=bad value='+' value=3>Bad</li>"
        "<li id=overflow value='2147483648'>Overflow</li>"
        "<li id=underflow value='-2147483649'>Underflow</li>"
        "<li id=empty value='' value=5>Empty</li>"
        "<li id=entity value='&#45;&#49;&#50;zz'>Entity</li>"
        "<li id=none>Default</li></ol>"
        "<ol id=invalid start='no' start=4><li>One</li></ol>"
        "<ol id=long start='999999999999999999999999999999'>Long</ol>"
        "<ul id=ul reversed start=4><li id=item start=9 reversed>Item</li></ul>"
        "<div id=div start=2 value=7 reversed>Other</div>";
    sb_view view = {0};
    view.limits = sb_default_limits();
    sb_document doc = {.arena.view = &view};
    assert(!sb_parse(&doc, (const unsigned char *)html, strlen(html)));
    assert(node(&doc, "a")->list_reversed && node(&doc, "a")->has_list_number &&
           node(&doc, "a")->list_number == 12);
    assert(node(&doc, "min")->has_list_number && node(&doc, "min")->list_number == INT32_MIN);
    assert(node(&doc, "max")->has_list_number && node(&doc, "max")->list_number == INT32_MAX);
    assert(node(&doc, "zero")->has_list_number && node(&doc, "zero")->list_number == 0);
    assert(node(&doc, "entity")->has_list_number && node(&doc, "entity")->list_number == -12);
    assert(!node(&doc, "bad")->has_list_number && !node(&doc, "overflow")->has_list_number &&
           !node(&doc, "underflow")->has_list_number && !node(&doc, "empty")->has_list_number &&
           !node(&doc, "none")->has_list_number && !node(&doc, "invalid")->has_list_number &&
           !node(&doc, "long")->has_list_number);
    assert(!node(&doc, "ul")->list_reversed && !node(&doc, "ul")->has_list_number &&
           !node(&doc, "item")->list_reversed && !node(&doc, "item")->has_list_number &&
           !node(&doc, "div")->list_reversed && !node(&doc, "div")->has_list_number);
    sb_release(&doc.arena);
    assert(!view.used);
    puts("ordered list attribute checks passed");
    return 0;
}
