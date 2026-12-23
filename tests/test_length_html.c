#include "core/internal.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static const sb_node *find(const sb_document *doc, const char *id) {
    for (size_t i = 0; i < doc->count; ++i)
        if (!strcmp(doc->nodes[i].id, id)) return &doc->nodes[i];
    assert(!"missing node");
    return NULL;
}
int main(void) {
    const char html[] =
        "<input id=plain value='Author'>"
        "<input id=valid MINLENGTH=' &#43;0012tail' maxlength='&#50;0x' value='Long author value'>"
        "<input id=zero minlength='-0suffix' maxlength='+0'>"
        "<input id=bad minlength='-1' minlength=4 maxlength='+' maxlength=5>"
        "<input id=empty minlength='' maxlength=' nope'>"
        "<input id=huge minlength='999999999999999999999999999999999' maxlength=2147483648>"
        "<input id=negative minlength='-000000001' maxlength='-999999999999999999999'>"
        "<input id=check type=checkbox minlength=2 maxlength=4>"
        "<input id=other type=password minlength=2 maxlength=4>"
        "<ol id=ol start='2147483648'><li id=li value='-2147483648'>Item</li></ol>";
    sb_view view = {0};
    view.limits = sb_default_limits();
    sb_document doc = {.arena.view = &view};
    assert(!sb_parse(&doc, (const unsigned char *)html, strlen(html)));
    const sb_field *plain = find(&doc, "plain")->field;
    const sb_field *valid = find(&doc, "valid")->field;
    const sb_field *zero = find(&doc, "zero")->field;
    const sb_field *bad = find(&doc, "bad")->field;
    const sb_field *empty = find(&doc, "empty")->field;
    const sb_field *huge = find(&doc, "huge")->field;
    const sb_field *negative = find(&doc, "negative")->field;
    assert(plain && plain->min_length == -1 && plain->max_length == -1 && !plain->user_edited);
    assert(valid && valid->min_length == 12 && valid->max_length == 20 &&
           !strcmp(valid->data, "Long author value") && !valid->user_edited);
    assert(zero && zero->min_length == 0 && zero->max_length == 0);
    assert(bad && bad->min_length == -1 && bad->max_length == -1);
    assert(empty && empty->min_length == -1 && empty->max_length == -1);
    assert(huge && huge->min_length == INT_MAX && huge->max_length == INT_MAX);
    assert(negative && negative->min_length == -1 && negative->max_length == -1);
    assert(find(&doc, "check")->checkbox && !find(&doc, "check")->field);
    assert(!find(&doc, "other")->field);
    assert(!find(&doc, "ol")->has_list_number);
    assert(find(&doc, "li")->has_list_number && find(&doc, "li")->list_number == INT32_MIN);
    sb_release(&doc.arena);
    assert(!view.used);
    puts("field length attribute checks passed");
    return 0;
}
