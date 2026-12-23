#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics metrics(void *ctx, int size, const char *text) {
    (void)ctx;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t find(const sb_document *doc, const char *tag) {
    for (size_t i = 0; i < doc->count; ++i)
        if (doc->nodes[i].tag && !strcmp(doc->nodes[i].tag, tag)) return i;
    return 0;
}
static void reject(sb_view *view, const char *xml) {
    sb_document doc = {0};
    doc.arena.view = view;
    size_t used = view->used;
    view->error = NULL;
    assert(sb_parse_xhtml(&doc, (const unsigned char *)xml, strlen(xml)) == -1);
    assert(!doc.nodes && !doc.count && !doc.arena.chunks && view->used == used);
}
int main(void) {
    sb_view view = {0};
    view.limits = sb_default_limits();
    const char xml[] = "<?xml version='1.0' encoding='UTF-8'?>\r\n"
                       "<!DOCTYPE html PUBLIC '-//W3C//DTD XHTML 1.0 Strict//EN' "
                       "'http://invalid.test/a.dtd'>"
                       "<html xmlns='http://www.w3.org/1999/xhtml'><head><title>A &amp; "
                       "B</title>"
                       "<style><![CDATA[div { color: green; }\r\n]]><![CDATA[p { color: red; "
                       "}]]></style>"
                       "<link rel='author' href='https://example.test/' /></head><body>"
                       "<p id='a&amp;b' Data-X='A&amp;B' data-x='' disabled='disabled'>Hello &#x1f600; &lt;world&gt;<!-- comment --></p><br "
                       "/></body></html>";
    sb_document doc = {0};
    doc.arena.view = &view;
    assert(sb_parse_xhtml(&doc, (const unsigned char *)xml, strlen(xml)) == 0);
    assert(!strcmp(doc.nodes[0].tag, "html"));
    assert(!strcmp(doc.title, "A & B"));
    size_t style = find(&doc, "style"), p = find(&doc, "p");
    assert(style && p && !strcmp(doc.nodes[p].id, "a&b"));
    assert(doc.nodes[0].xml_attributes && doc.nodes[p].xml_attributes);
    const sb_attr *attr = doc.nodes[p].attributes;
    assert(attr && !strcmp(attr->name, "id") && attr->value == doc.nodes[p].id);
    attr = attr->next;
    assert(attr && !strcmp(attr->name, "Data-X") && !strcmp(attr->value, "A&B"));
    attr = attr->next;
    assert(attr && !strcmp(attr->name, "data-x") && !strcmp(attr->value, ""));
    attr = attr->next;
    assert(attr && !strcmp(attr->name, "disabled") && !strcmp(attr->value, "disabled") && !attr->next);
    size_t first = doc.nodes[style].first;
    assert(first && !strcmp(doc.nodes[first].text, "div { color: green; }\n"));
    assert(!strcmp(doc.nodes[doc.nodes[first].next].text, "p { color: red; }"));
    assert(!strcmp(doc.nodes[doc.nodes[p].first].text, "Hello \xf0\x9f\x98\x80 <world>"));
    assert(find(&doc, "br"));
    sb_release(&doc.arena);

    const char *invalid[] = {
        "<html/>",
        "<html xmlns='wrong'/>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><p></html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><p a='1' a='2'/></html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><p a=1/></html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'>&unknown;</html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'>&#0;</html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><!-- a--b --></html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><![CDATA[unterminated</html>",
        "<!DOCTYPE html [<!ENTITY foo 'bar'>]><html "
        "xmlns='http://www.w3.org/1999/xhtml'/>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><script/></html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><input/></html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><!-- bad ---></html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'><svg xmlns='other'/></html>",
        "<html xmlns='http://www.w3.org/1999/xhtml'/><html/>",
        "<html xmlns='http://www.w3.org/1999/xhtml'>\xc0\x80</html>",
        "<?xml version='1.0' encoding='UTF-16'?><html "
        "xmlns='http://www.w3.org/1999/xhtml'/>"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) reject(&view, invalid[i]);
    {
        /* XHTML keeps its existing per-element attribute bound and rolls back. */
        char many[2048];
        size_t used = (size_t)snprintf(many, sizeof many,
            "<html xmlns='http://www.w3.org/1999/xhtml'><p");
        for (int i = 0; i < 65; ++i) {
            int n = snprintf(many + used, sizeof many - used, " a%d='x'", i);
            assert(n > 0 && (size_t)n < sizeof many - used);
            used += (size_t)n;
        }
        assert(snprintf(many + used, sizeof many - used, "/></html>") > 0);
        reject(&view, many);
    }
    view.limits.nodes = 1;
    reject(&view, "<html xmlns='http://www.w3.org/1999/xhtml'><body/></html>");
    view.limits = sb_default_limits();
    view.limits.depth = 1;
    reject(&view, "<html xmlns='http://www.w3.org/1999/xhtml'><body/></html>");
    view.limits = sb_default_limits();
    view.limits.input_bytes = 2;
    reject(&view, "<html xmlns='http://www.w3.org/1999/xhtml'/>");
    view.limits = sb_default_limits();

    sb_view *v = sb_view_create(metrics, NULL, NULL);
    assert(v && !sb_view_load_xhtml(v, xml, strlen(xml)) && !sb_view_layout(v, 320));
    assert(strstr(sb_view_text(v), "Hello"));
    assert(sb_view_load_xhtml(v, "<html>", 6) == -1);
    assert(strstr(sb_view_text(v), "Hello"));
    sb_view_destroy(v);
    return 0;
}
