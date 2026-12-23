#include "core/internal.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sb_metrics html_metrics(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static sb_document document(sb_view *view, const void *input, size_t length) {
    sb_document doc = {0};
    doc.arena.view = view;
    assert(sb_parse(&doc, input, length) == 0);
    return doc;
}
static size_t find(const sb_document *doc, const char *tag) {
    size_t i;
    for (i = 0; i < doc->count; i++)
        if (doc->nodes[i].tag && !strcmp(doc->nodes[i].tag, tag))
            return i;
    return 0;
}
static size_t by_id(const sb_document *doc, const char *id) {
    size_t i;
    for (i = 0; i < doc->count; i++)
        if (!strcmp(doc->nodes[i].id, id))
            return i;
    assert(!"missing node id");
    return 0;
}
static const char *child_text(const sb_document *doc, size_t parent) {
    size_t i = doc->nodes[parent].first;
    assert(i && !doc->nodes[i].tag);
    return doc->nodes[i].text;
}
int main(void) {
    sb_view view = {0};
    sb_document doc;
    size_t p, span;
    const char html[] = "<!doctype html><html><head><title>A &amp; B</title>"
                        "<style>p { color: #123456; }</style><script>bad <p>bad</script></head>"
                        "<body><p id='a&amp;b' class=\"one two\" style='color: #123456'>"
                        "x &#65; &#x1f600; &lt; &gt; &quot; &apos;<span>inside</span><br>tail"
                        "<div>block</div><!-- ignored --><unknown>kept</unknown></body></html>";
    view.limits = sb_default_limits();
    doc = document(&view, html, strlen(html));
    assert(!strcmp(doc.nodes[0].tag, "html"));
    assert(!strcmp(doc.title, "A & B"));
    assert(!strcmp(child_text(&doc, find(&doc, "style")), "p { color: #123456; }"));
    assert(!find(&doc, "script"));
    p = find(&doc, "p");
    span = find(&doc, "span");
    assert(p && span && doc.nodes[span].parent == p);
    assert(!strcmp(doc.nodes[p].id, "a&b"));
    assert(!strcmp(doc.nodes[p].classes, "one two"));
    assert(!strcmp(doc.nodes[p].inline_css, "color: #123456"));
    assert(!strcmp(child_text(&doc, p), "x A \xf0\x9f\x98\x80 < > \" '"));
    assert(doc.nodes[find(&doc, "div")].parent == find(&doc, "body"));
    assert(!strcmp(child_text(&doc, find(&doc, "unknown")), "kept"));
    sb_release(&doc.arena);
    {
        const unsigned char invalid[] = {0xef, 0xbb, 0xbf, 'a', '\r', '\n', 0, 0xff, 'b'};
        doc = document(&view, invalid, sizeof(invalid));
        assert(!strcmp(child_text(&doc, find(&doc, "body")), "a\n\xef\xbf\xbd\xef\xbf\xbd"
                                                             "b"));
        sb_release(&doc.arena);
    }
    {
        const char *html_void = "<head><meta charset=utf-8><link href=x></head>"
                                "<body><img src=x><input><h1 "
                                "style='display:inline'>Hi</h1><p>After</p>";
        doc = document(&view, html_void, strlen(html_void));
        assert(doc.nodes[find(&doc, "h1")].parent == find(&doc, "body"));
        assert(doc.nodes[find(&doc, "p")].parent == find(&doc, "body"));
        assert(!strcmp(doc.nodes[find(&doc, "h1")].inline_css, "display:inline"));
        sb_release(&doc.arena);
    }
    {
        const char *html = "<div id=outer/><span id=inner/>text<b>bold</b></span>tail</div>"
                           "<img src=picture/><span id=after>after</span>";
        doc = document(&view, html, strlen(html));
        size_t outer = by_id(&doc, "outer/"), inner = by_id(&doc, "inner/");
        size_t img = find(&doc, "img"), after = by_id(&doc, "after");
        assert(doc.nodes[inner].parent == outer);
        assert(!strcmp(child_text(&doc, inner), "text"));
        assert(doc.nodes[find(&doc, "b")].parent == inner);
        assert(!strcmp(doc.nodes[img].src, "picture/"));
        assert(doc.nodes[after].parent == find(&doc, "body"));
        sb_release(&doc.arena);
    }
    {
        const char *html = "<div id='outer'/><span id='inner'/>text</span>tail</div>"
                           "<area><base><br/><col><embed><hr><img><input><link><meta>"
                           "<param><source><track><wbr><span id=end>end</span>";
        doc = document(&view, html, strlen(html));
        size_t outer = by_id(&doc, "outer"), inner = by_id(&doc, "inner");
        assert(doc.nodes[inner].parent == outer);
        assert(!strcmp(child_text(&doc, inner), "text"));
        assert(doc.nodes[by_id(&doc, "end")].parent == find(&doc, "body"));
        sb_release(&doc.arena);
    }
    {
        const char *html = "<div id=a hidden></div><div id=b hidden=''></div>"
                           "<div id=c hidden=false></div><div id=d hidden=hidden></div>"
                           "<div id=e hidden=until-found hidden=false></div><div id=f></div>";
        doc = document(&view, html, strlen(html));
        assert(doc.nodes[by_id(&doc, "a")].hidden && doc.nodes[by_id(&doc, "b")].hidden);
        assert(doc.nodes[by_id(&doc, "c")].hidden && doc.nodes[by_id(&doc, "d")].hidden);
        assert(doc.nodes[by_id(&doc, "e")].hidden && !doc.nodes[by_id(&doc, "f")].hidden);
        sb_release(&doc.arena);
    }
    {
        const char *html = "<textarea>\r\nA &amp; <b>bold</b><style>p{display:none}</style>"
                           "<link href=x><script>bad()</script></textareax>"
                           "</TeXtArEa title='>'><p>after</p>";
        doc = document(&view, html, strlen(html));
        size_t textarea = find(&doc, "textarea");
        assert(!strcmp(child_text(&doc, textarea),
                       "A & <b>bold</b><style>p{display:none}</style>"
                       "<link href=x><script>bad()</script></textareax>"));
        assert(!find(&doc, "b") && !find(&doc, "style") && !find(&doc, "link") &&
               !find(&doc, "script"));
        assert(!strcmp(child_text(&doc, find(&doc, "p")), "after"));
        sb_release(&doc.arena);
    }
    {
        const char *inputs[] = {"<textarea>&#10;one</textarea>",
                                "<textarea>&#xA;one</textarea>",
                                "<textarea>&NewLine;one</textarea>",
                                "<textarea>one</textarea"};
        for (size_t k = 0; k < sizeof(inputs) / sizeof(inputs[0]); ++k) {
            doc = document(&view, inputs[k], strlen(inputs[k]));
            assert(!strcmp(child_text(&doc, find(&doc, "textarea")),
                           k == 3 ? "one</textarea" : "one"));
            sb_release(&doc.arena);
        }
        const char *html = "<textarea/>literal &lt;p&gt;</textarea><p>after</p>";
        doc = document(&view, html, strlen(html));
        assert(!strcmp(child_text(&doc, find(&doc, "textarea")), "literal <p>"));
        assert(!strcmp(child_text(&doc, find(&doc, "p")), "after"));
        sb_release(&doc.arena);
    }
    doc = document(&view, "< hello", 7);
    assert(!strcmp(child_text(&doc, find(&doc, "body")), "<"));
    sb_release(&doc.arena);
    {
        const char *refs = "<p id='&#000000000000000000000065;'>&#000000000000000000000065; "
                           "&#x000000000000000000000041; &#999999999999999999999999999999;</p>";
        doc = document(&view, refs, strlen(refs));
        p = find(&doc, "p");
        assert(!strcmp(doc.nodes[p].id, "A"));
        assert(!strcmp(child_text(&doc, p), "A A \xef\xbf\xbd"));
        sb_release(&doc.arena);
    }
    {
        size_t a, b, c;
        doc = document(&view, "1<2", 3);
        a = doc.nodes[find(&doc, "body")].first;
        b = doc.nodes[a].next;
        c = doc.nodes[b].next;
        assert(!strcmp(doc.nodes[a].text, "1"));
        assert(!strcmp(doc.nodes[b].text, "<"));
        assert(!strcmp(doc.nodes[c].text, "2"));
        sb_release(&doc.arena);
    }
    doc = document(&view, "hello<!-- unfinished", strlen("hello<!-- unfinished"));
    assert(!strcmp(child_text(&doc, find(&doc, "body")), "hello"));
    sb_release(&doc.arena);
    doc = document(&view, "<p id='unfinished", strlen("<p id='unfinished"));
    assert(!strcmp(doc.nodes[find(&doc, "p")].id, "unfinished"));
    sb_release(&doc.arena);
    doc = document(&view, "<title>unfinished &amp;", strlen("<title>unfinished &amp;"));
    assert(!strcmp(doc.title, "unfinished &"));
    sb_release(&doc.arena);
    doc = document(&view, "<style>p { color: red", strlen("<style>p { color: red"));
    assert(!strcmp(child_text(&doc, find(&doc, "style")), "p { color: red"));
    sb_release(&doc.arena);
    doc = document(&view, "<script>unfinished <p>bad", strlen("<script>unfinished <p>bad"));
    assert(!find(&doc, "script") && !find(&doc, "p"));
    sb_release(&doc.arena);
    assert(view.used == 0);
    {
        const char *links = "<a href='' href='#ignored' name='x&amp;y' name='later'>first"
                            "<span><a href='#two&#x20;three'>second</a>after</span>"
                            "<a name=empty>named</a><a>plain</a>";
        size_t first, second, named, plain;
        doc = document(&view, links, strlen(links));
        first = find(&doc, "a");
        second = doc.nodes[first].next;
        assert(first && second && !strcmp(doc.nodes[first].href, ""));
        assert(sb_style_document(&doc) == 0);
        assert(doc.nodes[first].style.color == 0x1459aa);
        assert(doc.nodes[doc.nodes[first].first].style.color == 0x1459aa);
        assert(!strcmp(doc.nodes[first].name, "x&y"));
        assert(doc.nodes[second].tag && !strcmp(doc.nodes[second].tag, "a"));
        assert(doc.nodes[second].parent == doc.nodes[first].parent);
        assert(!strcmp(doc.nodes[second].href, "#two three"));
        named = doc.nodes[second].next;
        while (named && (!doc.nodes[named].tag || strcmp(doc.nodes[named].tag, "a")))
            named = doc.nodes[named].next;
        assert(named && !doc.nodes[named].href && !strcmp(doc.nodes[named].name, "empty"));
        plain = doc.nodes[named].next;
        assert(plain && !doc.nodes[plain].href && !doc.nodes[plain].name);
        sb_release(&doc.arena);
    }
    {
        const char *resources = "<head><link rel='' rel='stylesheet' href='a&amp;b.css' "
                                "href='ignored.css'></head><body>"
                                "<img src='' src='later.bmp' alt='An &amp; image' alt='later'>"
                                "<img><link rel=stylesheet href=site.css><p>Visible</p></body>";
        doc = document(&view, resources, strlen(resources));
        size_t link = find(&doc, "link"), img = find(&doc, "img");
        assert(link && !strcmp(doc.nodes[link].rel, ""));
        assert(!strcmp(doc.nodes[link].href, "a&b.css"));
        assert(img && !strcmp(doc.nodes[img].src, ""));
        assert(!strcmp(doc.nodes[img].alt, "An & image"));
        size_t second = doc.nodes[img].next;
        assert(second && !doc.nodes[second].src && !doc.nodes[second].alt);
        assert(sb_style_document(&doc) == 0);
        assert(doc.nodes[link].style.display == SB_NONE);
        assert(doc.nodes[find(&doc, "p")].parent == find(&doc, "body"));
        sb_release(&doc.arena);
    }
    {
        const char *images = "<img id=valid width=' &#x31;&#50; \t' height='32767'>"
                             "<img id=zero width='000' height='0'>"
                             "<img id=invalid width='-1' width='12' height='101%' height='22'>"
                             "<img id=empty width='' width='3' height='  '>"
                             "<img id=overflow width='32768' height='999999999999999999'>"
                             "<img id=units width='17px' height='+2'>"
                             "<img id=duplicate WIDTH=17 width=19 HEIGHT=5 height=7>"
                             "<img id=absent><div id=other width=33 height=44></div>";
        size_t valid, zero, invalid, empty, overflow, units, duplicate, absent, other;
        doc = document(&view, images, strlen(images));
        valid = by_id(&doc, "valid");
        zero = by_id(&doc, "zero");
        invalid = by_id(&doc, "invalid");
        empty = by_id(&doc, "empty");
        overflow = by_id(&doc, "overflow");
        units = by_id(&doc, "units");
        duplicate = by_id(&doc, "duplicate");
        absent = by_id(&doc, "absent");
        other = by_id(&doc, "other");
        assert(doc.nodes[valid].hint_width == 12 && doc.nodes[valid].hint_height == 32767);
        assert(!doc.nodes[valid].image_width && !doc.nodes[valid].image_height);
        assert(doc.nodes[zero].hint_width == INT_MIN && doc.nodes[zero].hint_height == INT_MIN);
        assert(!doc.nodes[invalid].hint_width && !doc.nodes[invalid].hint_height);
        assert(!doc.nodes[empty].hint_width && !doc.nodes[empty].hint_height);
        assert(!doc.nodes[overflow].hint_width && !doc.nodes[overflow].hint_height);
        assert(!doc.nodes[units].hint_width && !doc.nodes[units].hint_height);
        assert(doc.nodes[duplicate].hint_width == 17 && doc.nodes[duplicate].hint_height == 5);
        assert(!doc.nodes[absent].hint_width && !doc.nodes[absent].hint_height);
        assert(!doc.nodes[other].hint_width && !doc.nodes[other].hint_height);
        sb_release(&doc.arena);
    }
    {
        const char *sections =
            "<main id=main><p id=p>intro<span>inside</span>"
            "<section id=section><h1 id=h1>one<h2 id=h2>two</h1>"
            "<article id=article><p id=p2>text<aside id=aside>note</aside></article>"
            "</section><unknown id=u><span id=s>kept</span></unknown></main>";
        size_t main, section, h1, h2;
        doc = document(&view, sections, strlen(sections));
        main = by_id(&doc, "main");
        section = by_id(&doc, "section");
        h1 = by_id(&doc, "h1");
        h2 = by_id(&doc, "h2");
        assert(doc.nodes[by_id(&doc, "p")].parent == main);
        assert(doc.nodes[section].parent == main);
        assert(doc.nodes[h1].parent == section && doc.nodes[h2].parent == section);
        assert(doc.nodes[by_id(&doc, "article")].parent == section);
        assert(doc.nodes[by_id(&doc, "aside")].parent == by_id(&doc, "article"));
        assert(doc.nodes[by_id(&doc, "s")].parent == by_id(&doc, "u"));
        sb_release(&doc.arena);
    }
    {
        const char *lists =
            "<ul id=outer><li id=a>A<ul id=nested><li id=b>B<li id=c>C</ul>"
            "<li id=d>D<ol id=numbered><li id=e>E<li id=f>F</ol></ul>"
            "<dl id=defs><dt id=t1>Term<dd id=d1>definition<dt id=t2>Next<dd id=d2>Last</dl>";
        doc = document(&view, lists, strlen(lists));
        assert(doc.nodes[by_id(&doc, "a")].parent == by_id(&doc, "outer"));
        assert(doc.nodes[by_id(&doc, "nested")].parent == by_id(&doc, "a"));
        assert(doc.nodes[by_id(&doc, "b")].parent == by_id(&doc, "nested"));
        assert(doc.nodes[by_id(&doc, "c")].parent == by_id(&doc, "nested"));
        assert(doc.nodes[by_id(&doc, "d")].parent == by_id(&doc, "outer"));
        assert(doc.nodes[by_id(&doc, "e")].parent == by_id(&doc, "numbered"));
        assert(doc.nodes[by_id(&doc, "f")].parent == by_id(&doc, "numbered"));
        assert(doc.nodes[by_id(&doc, "t1")].parent == by_id(&doc, "defs"));
        assert(doc.nodes[by_id(&doc, "d1")].parent == by_id(&doc, "defs"));
        assert(doc.nodes[by_id(&doc, "t2")].parent == by_id(&doc, "defs"));
        assert(doc.nodes[by_id(&doc, "d2")].parent == by_id(&doc, "defs"));
        sb_release(&doc.arena);
    }
    {
        const char *plain = "<p id=before>Before<plaintext id=raw/>\r\n"
                            "  a &amp; <b id=fake>bold</b></plaintext><p>after</p>";
        doc = document(&view, plain, strlen(plain));
        size_t raw = by_id(&doc, "raw/");
        assert(!strcmp(doc.nodes[raw].tag, "plaintext"));
        assert(doc.nodes[raw].parent == find(&doc, "body"));
        assert(!strcmp(child_text(&doc, raw), "\n  a &amp; <b id=fake>bold</b></plaintext><p>after</p>"));
        assert(!find(&doc, "b") && doc.nodes[find(&doc, "p")].next == raw);
        sb_release(&doc.arena);
    }
    {
        const unsigned char plain[] = "<plaintext>one\r\ntwo &lt;";
        doc = document(&view, plain, sizeof plain - 1);
        assert(!strcmp(child_text(&doc, find(&doc, "plaintext")), "one\ntwo &lt;"));
        sb_release(&doc.arena);
        doc = document(&view, "<plaintext>", 11);
        assert(find(&doc, "plaintext") && !doc.nodes[find(&doc, "plaintext")].first);
        sb_release(&doc.arena);
    }
    {
        const char *actual = "<plaintext>a  b\nc &amp;";
        const char *reference = "<pre>a  b\nc &amp;amp;</pre>";
        sb_view *a = sb_view_create(html_metrics, NULL, NULL);
        sb_view *b = sb_view_create(html_metrics, NULL, NULL);
        assert(a && b && !sb_view_load_html(a, actual, strlen(actual)) &&
               !sb_view_load_html(b, reference, strlen(reference)) &&
               !sb_view_layout(a, 200) && !sb_view_layout(b, 200));
        assert(!strcmp(sb_view_text(a), sb_view_text(b)));
        assert(a->layout.count == b->layout.count);
        size_t lines = 0;
        int first_y = -1, last_y = -1;
        for (size_t i = 0; i < a->layout.count; ++i) {
            const sb_command *left = &a->layout.commands[i], *right = &b->layout.commands[i];
            assert(left->op == right->op && left->x == right->x && left->y == right->y &&
                   left->w == right->w && left->h == right->h);
            if (left->op == SB_TEXT) {
                assert(!strcmp(left->text, right->text));
                if (first_y < 0) first_y = left->y;
                last_y = left->y;
                ++lines;
            }
        }
        assert(lines >= 2 && last_y > first_y);
        sb_view_destroy(a);
        sb_view_destroy(b);
        const char *styled = "<style>plaintext{display:inline;white-space:normal}</style>"
                             "<plaintext>a  b";
        doc = document(&view, styled, strlen(styled));
        assert(!sb_style_document(&doc));
        assert(doc.nodes[find(&doc, "plaintext")].style.display == SB_INLINE &&
               !doc.nodes[find(&doc, "plaintext")].style.pre);
        sb_release(&doc.arena);
    }
    {
        sb_document limited = {0};
        limited.arena.view = &view;
        view.limits.depth = 3;
        const char *plain = "<div><plaintext>text";
        assert(sb_parse(&limited, (const unsigned char *)plain, strlen(plain)) == -1);
        sb_release(&limited.arena);
        view.error = NULL;
        view.limits = sb_default_limits();
        const char *small = "<plaintext>x";
        limited = (sb_document){0}; limited.arena.view = &view;
        view.limits.nodes = 4;
        assert(sb_parse(&limited, (const unsigned char *)small, strlen(small)) == -1);
        sb_release(&limited.arena);
        view.error = NULL;
        view.limits = sb_default_limits();
        limited = (sb_document){0}; limited.arena.view = &view;
        view.limits.input_bytes = strlen(small) - 1;
        assert(sb_parse(&limited, (const unsigned char *)small, strlen(small)) == -1);
        sb_release(&limited.arena);
        view.error = NULL;
        view.limits = sb_default_limits();
    }
    {
        const char *pre = "<pre id=a>\r\nfirst\r\nsecond</pre><pre id=b>\n\nline</pre>"
                          "<pre id=c><!--comment-->\nretained</pre><pre id=d>none</pre>"
                          "<pre id=e>&#10;encoded</pre>";
        doc = document(&view, pre, strlen(pre));
        assert(!strcmp(child_text(&doc, by_id(&doc, "a")), "first\nsecond"));
        assert(!strcmp(child_text(&doc, by_id(&doc, "b")), "\nline"));
        assert(!strcmp(child_text(&doc, by_id(&doc, "c")), "\nretained"));
        assert(!strcmp(child_text(&doc, by_id(&doc, "d")), "none"));
        assert(!strcmp(child_text(&doc, by_id(&doc, "e")), "encoded"));
        sb_release(&doc.arena);
    }
    {
        const char *forms =
            "<p id=before>before<form id=form>"
            "<label id=explicit for='c&amp;x' for=wrong>Accept</label>"
            "<input id='c&amp;x' type='CHECK&#x42;OX' type=text name='na&amp;me' name=second "
            "value='' value=second checked=false disabled=no>"
            "<label id=implicit><span><input id=inner type=checkbox></span></label>"
            "<label id=unsupported><input type=password><input id=later type=checkbox></label>"
            "<label id=hiddenfirst><input type=hidden><input id=afterhidden type=checkbox></label>"
            "<div id=dupe></div><input id=dupe type=checkbox><label id=duplicate "
            "for=dupe>Bad</label>"
            "<input id=disabled type=checkbox disabled style='display:none'>"
            "<label id=hiddenlabel for=disabled>Hidden</label>"
            "<label id=emptyfor for='' for=inner><input type=checkbox></label>"
            "<input id=emptytype type='' type=checkbox name='' name=second>"
            "<input id=wrongtype type=' checkbox ' style='display:block'>"
            "<input id=emptyid id=second type=checkbox>"
            "</form>";
        size_t form, target, implicit, afterhidden, disabled, emptytype, wrongtype, emptyid;
        doc = document(&view, forms, strlen(forms));
        form = by_id(&doc, "form");
        target = by_id(&doc, "c&x");
        implicit = by_id(&doc, "inner");
        afterhidden = by_id(&doc, "afterhidden");
        disabled = by_id(&doc, "disabled");
        emptytype = by_id(&doc, "emptytype");
        wrongtype = by_id(&doc, "wrongtype");
        emptyid = by_id(&doc, "emptyid");
        assert(doc.nodes[form].parent == find(&doc, "body"));
        assert(doc.nodes[by_id(&doc, "before")].parent == find(&doc, "body"));
        assert(doc.nodes[target].checkbox && doc.nodes[target].checked &&
               doc.nodes[target].disabled);
        assert(!strcmp(doc.nodes[target].type, "CHECKBOX"));
        assert(!strcmp(doc.nodes[target].name, "na&me") && !strcmp(doc.nodes[target].value, ""));
        assert(doc.nodes[by_id(&doc, "explicit")].labeled_control == target);
        assert(doc.nodes[by_id(&doc, "implicit")].labeled_control == implicit);
        assert(!doc.nodes[by_id(&doc, "unsupported")].labeled_control);
        assert(doc.nodes[by_id(&doc, "hiddenfirst")].labeled_control == afterhidden);
        assert(!doc.nodes[by_id(&doc, "duplicate")].labeled_control);
        assert(doc.nodes[by_id(&doc, "hiddenlabel")].labeled_control == disabled);
        assert(!doc.nodes[by_id(&doc, "emptyfor")].labeled_control);
        assert(!doc.nodes[emptytype].checkbox && !strcmp(doc.nodes[emptytype].name, ""));
        assert(!doc.nodes[wrongtype].checkbox && doc.nodes[emptyid].checkbox);
        assert(sb_style_document(&doc) == 0);
        assert(doc.nodes[form].style.display == SB_BLOCK);
        assert(doc.nodes[target].style.display == SB_INLINE);
        assert(doc.nodes[disabled].style.display == SB_NONE);
        assert(doc.nodes[emptytype].field && doc.nodes[emptytype].style.display == SB_INLINE);
        assert(!doc.nodes[wrongtype].field && doc.nodes[wrongtype].style.display == SB_NONE);
        sb_release(&doc.arena);
    }
    {
        const char *fields =
            "<label id=explicitfield for='field&amp;id'>Name</label>"
            "<input id='field&amp;id' name='q' value='A&#10;B&#13;C&amp;é' disabled>"
            "<label id=implicitfield><span><input id=text type='Te&#88;t' "
            "value=hello></span></label>"
            "<input id=empty type='' value=''>"
            "<input id=default><input id=password type=password value=secret>"
            "<label id=blockfirst><input type=password><input type=text></label>";
        size_t field, typed, empty, def, password;
        doc = document(&view, fields, strlen(fields));
        field = by_id(&doc, "field&id");
        typed = by_id(&doc, "text");
        empty = by_id(&doc, "empty");
        def = by_id(&doc, "default");
        password = by_id(&doc, "password");
        assert(doc.nodes[field].field && doc.nodes[field].disabled);
        assert(!strcmp(doc.nodes[field].field->data, "ABC&é"));
        assert(doc.nodes[field].field->anchor == strlen("ABC&é") &&
               doc.nodes[field].field->focus == strlen("ABC&é"));
        assert(doc.nodes[by_id(&doc, "explicitfield")].labeled_control == field);
        assert(doc.nodes[typed].field && !strcmp(doc.nodes[typed].field->data, "hello"));
        assert(doc.nodes[by_id(&doc, "implicitfield")].labeled_control == typed);
        assert(doc.nodes[empty].field && doc.nodes[def].field);
        assert(!doc.nodes[def].field->data[0] && !doc.nodes[def].field->focus);
        assert(!doc.nodes[password].field && !doc.nodes[password].checkbox);
        assert(!doc.nodes[by_id(&doc, "blockfirst")].labeled_control);
        assert(sb_style_document(&doc) == 0);
        assert(doc.nodes[field].style.display == SB_INLINE &&
               doc.nodes[typed].style.display == SB_INLINE);
        assert(doc.nodes[password].style.display == SB_NONE);
        sb_release(&doc.arena);
    }
    {
        /* Values are byte bounded after newline removal, without truncation. */
        const char *prefix = "<input value='";
        size_t p = strlen(prefix), max = SB_FIELD_CAPACITY - 1;
        char *html = malloc(p + max + 16);
        sb_document rejected = {0};
        assert(html && max % 2 == 0);
        memcpy(html, prefix, p);
        for (size_t i = 0; i < max; i += 2) {
            html[p + i] = (char)0xc3;
            html[p + i + 1] = (char)0xa9;
        }
        memcpy(html + p + max, "'>", 3);
        doc = document(&view, html, p + max + 2);
        assert(doc.nodes[find(&doc, "input")].field);
        assert(strlen(doc.nodes[find(&doc, "input")].field->data) == max);
        assert(doc.nodes[find(&doc, "input")].field->focus == max);
        sb_release(&doc.arena);
        memcpy(html + p + max, "&#10;&#13;'>", sizeof("&#10;&#13;'>"));
        doc = document(&view, html, p + max + strlen("&#10;&#13;'>"));
        assert(strlen(doc.nodes[find(&doc, "input")].field->data) == max);
        sb_release(&doc.arena);
        html[p + max] = 'x';
        memcpy(html + p + max + 1, "'>", 3);
        rejected.arena.view = &view;
        view.error = NULL;
        assert(sb_parse(&rejected, (const unsigned char *)html, p + max + 3) == -1);
        assert(view.error && strstr(view.error, "field value limit"));
        sb_release(&rejected.arena);
        view.error = NULL;
        free(html);
    }
    {
        const char *choices = "<style>option {display:block} #unsupported {display:inline}</style>"
                              "<label id=explicitselect for=select>Choice</label>"
                              "<select id=select name='n&amp;ame' name=ignored disabled>"
                              "<option value='x&amp;y' selected> first \n choice "
                              "<option label=' visible ' label=ignored value='' value=ignored "
                              "selected disabled> text "
                              "<option>  Café <span> green  </span> tea  </select>"
                              "<label id=implicitselect><select id=implicit><option "
                              "disabled>A<option>B</select></label>"
                              "<select id=empty></select><select id=alldisabled><option "
                              "disabled>A<option disabled>B</select>"
                              "<select id=unsupported multiple><option>not displayed</select>"
                              "<select id=sized size=2><option>not displayed</select>"
                              "<label id=unsupportedlabel for=unsupported>unsupported</label>";
        size_t select, implicit, empty, alldisabled, unsupported, sized;
        sb_choice *choice;
        doc = document(&view, choices, strlen(choices));
        select = by_id(&doc, "select");
        implicit = by_id(&doc, "implicit");
        empty = by_id(&doc, "empty");
        alldisabled = by_id(&doc, "alldisabled");
        unsupported = by_id(&doc, "unsupported");
        sized = by_id(&doc, "sized");
        choice = doc.nodes[select].choice;
        assert(choice && choice->count == 3 && choice->selected == 1);
        assert(doc.nodes[select].disabled && !strcmp(doc.nodes[select].name, "n&ame"));
        assert(!strcmp(choice->options[0].label, "first choice"));
        assert(!strcmp(choice->options[0].value, "x&y"));
        assert(!strcmp(choice->options[1].label, " visible ") && !*choice->options[1].value &&
               choice->options[1].disabled);
        assert(!strcmp(choice->options[2].label, "Café green tea") &&
               !strcmp(choice->options[2].value, "Café green tea"));
        assert(doc.nodes[by_id(&doc, "explicitselect")].labeled_control == select);
        assert(doc.nodes[by_id(&doc, "implicitselect")].labeled_control == implicit);
        assert(doc.nodes[implicit].choice && doc.nodes[implicit].choice->selected == 1);
        assert(doc.nodes[empty].choice && doc.nodes[empty].choice->selected == SIZE_MAX);
        assert(doc.nodes[alldisabled].choice &&
               doc.nodes[alldisabled].choice->selected == SIZE_MAX);
        assert(!doc.nodes[unsupported].choice && !doc.nodes[sized].choice);
        assert(!doc.nodes[by_id(&doc, "unsupportedlabel")].labeled_control);
        assert(!sb_style_document(&doc));
        assert(doc.nodes[select].style.display == SB_INLINE);
        assert(doc.nodes[unsupported].style.display == SB_NONE &&
               doc.nodes[sized].style.display == SB_NONE);
        assert(doc.nodes[find(&doc, "option")].style.display == SB_NONE);
        sb_release(&doc.arena);
    }
    {
        const char *markup =
            "<select id=direct size='1' size='9'>"
            "<optgroup><option>ignored</option></optgroup><option>accepted</select>"
            "<select id=too-many size=' +0002 ' size=1><option>x</select>"
            "<select id=emptyname name='' name=ignored><option label='' "
            "label=ignored value=explicit>fallback</select>";
        doc = document(&view, markup, strlen(markup));
        sb_choice *direct = doc.nodes[by_id(&doc, "direct")].choice;
        assert(direct && direct->count == 1 && !strcmp(direct->options[0].label, "accepted"));
        assert(!doc.nodes[by_id(&doc, "too-many")].choice);
        sb_node *node = &doc.nodes[by_id(&doc, "emptyname")];
        assert(node->choice && !strcmp(node->name, "") &&
               !strcmp(node->choice->options[0].label, "fallback"));
        assert(!strcmp(node->choice->options[0].value, "explicit"));
        sb_release(&doc.arena);
    }
    {
        /* Inline text and label recovery must not expose option descendants. */
        const char *markup =
            "<label id=wrapper>Before <select id=control name='search&amp;scope' name=ignored "
            "size=invalid size=3><option label='' value='' value=ignored> Secret option "
            "<option selected>Chosen option</select> After</label>"
            "<label id=broken>More<select><option>Hidden child</label>"
            "<option>Hidden orphan</option><p>Visible ending</p>";
        size_t wrapper, control, broken;
        doc = document(&view, markup, strlen(markup));
        wrapper = by_id(&doc, "wrapper");
        control = by_id(&doc, "control");
        broken = by_id(&doc, "broken");
        assert(doc.nodes[wrapper].labeled_control == control);
        assert(doc.nodes[broken].labeled_control &&
               doc.nodes[doc.nodes[broken].labeled_control].choice);
        assert(!strcmp(doc.nodes[control].name, "search&scope"));
        assert(doc.nodes[control].choice && doc.nodes[control].choice->count == 2 &&
               doc.nodes[control].choice->selected == 1);
        assert(!strcmp(doc.nodes[control].choice->options[0].label, "Secret option"));
        assert(!strcmp(doc.nodes[control].choice->options[0].value, ""));
        assert(!sb_style_document(&doc));
        for (size_t i = 0; i < doc.count; i++)
            if (doc.nodes[i].tag && !strcmp(doc.nodes[i].tag, "option"))
                assert(doc.nodes[i].style.display == SB_NONE);
        sb_release(&doc.arena);
        {
            sb_view *page = sb_view_create(html_metrics, NULL, NULL);
            assert(page && !sb_view_load_html(page, markup, strlen(markup)) &&
                   !sb_view_layout(page, 300));
            const char *text = sb_view_text(page);
            assert(strstr(text, "Before") && strstr(text, "After") &&
                   strstr(text, "Visible ending"));
            assert(!strstr(text, "Secret option") && !strstr(text, "Chosen option") &&
                   !strstr(text, "Hidden child") && !strstr(text, "Hidden orphan"));
            sb_view_destroy(page);
        }
    }
    {
        /* The option bound is enforced for both supported and unsupported modes. */
        char options[4096];
        const char *prefix = "<select>";
        size_t used = strlen(prefix);
        memcpy(options, prefix, used);
        for (int i = 0; i < SB_OPTION_LIMIT; ++i) {
            const char *option = "<option>x";
            memcpy(options + used, option, strlen(option));
            used += strlen(option);
        }
        memcpy(options + used, "</select>", sizeof("</select>"));
        doc = document(&view, options, used + strlen("</select>"));
        assert(doc.nodes[find(&doc, "select")].choice->count == SB_OPTION_LIMIT);
        sb_release(&doc.arena);
        memcpy(options + used, "<option>x</select>", sizeof("<option>x</select>"));
        {
            sb_document rejected = {0};
            rejected.arena.view = &view;
            view.error = NULL;
            assert(sb_parse(&rejected, (const unsigned char *)options,
                            used + strlen("<option>x</select>")) == -1);
            assert(view.error && strstr(view.error, "option limit"));
            sb_release(&rejected.arena);
            view.error = NULL;
        }
        {
            char unsupported[4096];
            int n = snprintf(unsupported, sizeof(unsupported), "<select multiple>%s",
                             options + strlen("<select>"));
            sb_document rejected = {0};
            assert(n > 0 && (size_t)n < sizeof(unsupported));
            rejected.arena.view = &view;
            assert(sb_parse(&rejected, (const unsigned char *)unsupported, (size_t)n) == -1);
            assert(view.error && strstr(view.error, "option limit"));
            sb_release(&rejected.arena);
            view.error = NULL;
        }
    }
    {
        const char *forms =
            "<form id=f action='/submit?a=1&amp;b=2' action=/ignored method=PoSt method=GET "
            "enctype='text/plain' enctype='ignored'>"
            "<label id=explicitbutton for=send>Send it</label>"
            "<div><button id=send type='' type=reset name='submit&amp;name' name=ignored "
            "value='' value=ignored>  Send <span>now &amp; go</span> </button></div>"
            "<label id=implicitbutton>Prompt <button id=inner>Inner</button></label>"
            "<input id=submit type='SUB&#77;IT' name=which value='Go &amp; stay' disabled>"
            "<input id=default type=submit><input id=empty type=submit value=''>"
            "<button id=reset type=reset>Reset</button><button id=plain type=button>Plain</button>"
            "<button id=typed type='SUB&#77;IT' disabled>Typed</button>"
            "<input id=check type=checkbox><input id=field type=text>"
            "<select id=select><option>one</select>"
            "<input id=override type=submit form=other>"
            "<button id=action formaction='/x'>Action</button>"
            "<button id=method formmethod=post>Method</button>"
            "<button id=encoding formenctype='text/plain'>Encoding</button>"
            "<button id=target formtarget='_blank'>Target</button>"
            "</form><input id=outside type=submit form=f>"
            "<form id=targetform target='_blank'></form>";
        size_t form, send, inner, submit, reset;
        doc = document(&view, forms, strlen(forms));
        form = by_id(&doc, "f");
        send = by_id(&doc, "send");
        inner = by_id(&doc, "inner");
        submit = by_id(&doc, "submit");
        reset = by_id(&doc, "reset");
        assert(!strcmp(doc.nodes[form].action, "/submit?a=1&b=2"));
        assert(!strcmp(doc.nodes[form].method, "PoSt") &&
               !strcmp(doc.nodes[form].enctype, "text/plain"));
        assert(!strcmp(doc.nodes[send].button, "Send now & go"));
        assert(!strcmp(doc.nodes[send].name, "submit&name") && !strcmp(doc.nodes[send].value, ""));
        assert(doc.nodes[by_id(&doc, "explicitbutton")].labeled_control == send);
        assert(doc.nodes[by_id(&doc, "implicitbutton")].labeled_control == inner);
        assert(doc.nodes[send].form == form && doc.nodes[inner].form == form);
        assert(doc.nodes[submit].disabled && doc.nodes[submit].form == form);
        assert(!strcmp(doc.nodes[submit].button, "Go & stay"));
        assert(!strcmp(doc.nodes[by_id(&doc, "default")].button, "Submit"));
        assert(doc.nodes[by_id(&doc, "empty")].button && !*doc.nodes[by_id(&doc, "empty")].button);
        assert(!doc.nodes[reset].button && !doc.nodes[by_id(&doc, "plain")].button);
        assert(doc.nodes[by_id(&doc, "typed")].disabled &&
               !strcmp(doc.nodes[by_id(&doc, "typed")].button, "Typed"));
        assert(doc.nodes[by_id(&doc, "check")].form == form &&
               doc.nodes[by_id(&doc, "field")].form == form &&
               doc.nodes[by_id(&doc, "select")].form == form);
        assert(doc.nodes[by_id(&doc, "override")].form_override &&
               doc.nodes[by_id(&doc, "outside")].form_override &&
               !doc.nodes[by_id(&doc, "outside")].form);
        assert(doc.nodes[by_id(&doc, "action")].form_override &&
               doc.nodes[by_id(&doc, "method")].form_override &&
               doc.nodes[by_id(&doc, "encoding")].form_override &&
               doc.nodes[by_id(&doc, "target")].form_override);
        assert(doc.nodes[by_id(&doc, "targetform")].form_override);
        assert(!sb_style_document(&doc));
        assert(doc.nodes[form].style.display == SB_BLOCK &&
               doc.nodes[send].style.display == SB_INLINE &&
               doc.nodes[submit].style.display == SB_INLINE);
        sb_release(&doc.arena);
    }
    {
        const char *implicit_only = "<label><span><input type=checkbox></span></label>"
                                    "<label><input type=password><input type=checkbox></label>";
        size_t first_label, second_label, target;
        doc = document(&view, implicit_only, strlen(implicit_only));
        first_label = find(&doc, "label");
        second_label = doc.nodes[first_label].next;
        target = doc.nodes[first_label].labeled_control;
        assert(target && doc.nodes[target].checkbox);
        assert(second_label && !doc.nodes[second_label].labeled_control);
        sb_release(&doc.arena);
    }
    {
        const char *explicit_only = "<label for=claim></label><input id='' id=claim type=checkbox>"
                                    "<label for=missing></label>";
        size_t first_label;
        doc = document(&view, explicit_only, strlen(explicit_only));
        first_label = find(&doc, "label");
        assert(first_label && !doc.nodes[first_label].labeled_control);
        assert(!doc.nodes[find(&doc, "input")].id[0]);
        sb_release(&doc.arena);
    }
    {
        /* Thousands of forward references exercise bounded association work. */
        size_t capacity = 300000, used = 0;
        char *many = malloc(capacity);
        assert(many);
        for (int i = 0; i < 2000; i++) {
            int n = snprintf(many + used, capacity - used,
                             "<label for=x%d></label><input type=checkbox id=x%d>", i, i);
            assert(n > 0 && (size_t)n < capacity - used);
            used += (size_t)n;
        }
        doc = document(&view, many, used);
        for (size_t i = 0; i < doc.count; i++) {
            if (doc.nodes[i].tag && !strcmp(doc.nodes[i].tag, "label")) {
                size_t target = doc.nodes[i].labeled_control;
                assert(target && doc.nodes[target].checkbox &&
                       !strcmp(doc.nodes[i].label_for, doc.nodes[target].id));
            }
        }
        sb_release(&doc.arena);
        free(many);
    }
    {
        const char *hints = "<style>.reset{text-align:left}</style>"
                            "<div id=outer AliGN=MiDDle><p id=child>Centered</p>"
                            "<h6 id=title align='r&#105;ght'>Right</h6>"
                            "<p id=override align=right class=reset>Left</p>"
                            "<div id=explicit align=left>Left</div></div>"
                            "<p id=bad align=middle>Left</p><p id=space align=' right'>Left</p>"
                            "<h1 id=dup align=bad align=right>Left</h1>"
                            "<span id=span align=center>Left</span>"
                            "<center><p id=legacy>Centered</p></center>";
        doc = document(&view, hints, strlen(hints));
        assert(!sb_style_document(&doc));
        assert(doc.nodes[by_id(&doc, "outer")].style.text_align == SB_ALIGN_CENTER);
        assert(doc.nodes[by_id(&doc, "child")].style.text_align == SB_ALIGN_CENTER);
        assert(doc.nodes[by_id(&doc, "title")].style.text_align == SB_ALIGN_RIGHT);
        assert(doc.nodes[by_id(&doc, "override")].style.text_align == SB_ALIGN_LEFT);
        assert(doc.nodes[by_id(&doc, "explicit")].style.text_align == SB_ALIGN_LEFT);
        assert(!doc.nodes[by_id(&doc, "bad")].hint_align);
        assert(!doc.nodes[by_id(&doc, "space")].hint_align);
        assert(!doc.nodes[by_id(&doc, "dup")].hint_align);
        assert(!doc.nodes[by_id(&doc, "span")].hint_align);
        assert(doc.nodes[find(&doc, "center")].style.display == SB_BLOCK);
        assert(doc.nodes[by_id(&doc, "legacy")].style.text_align == SB_ALIGN_CENTER);
        sb_release(&doc.arena);
    }
    {
        const char *html_attrs = "<html DATA-root='one'><html data-root='two'>"
            "<body X='a'><body x='b'>"
            "<div id=target Data-Foo='A&amp;B' data-foo=second disabled EMPTY='' "
            "CLASS='x' class='y'></div>";
        doc = document(&view, html_attrs, strlen(html_attrs));
        size_t target = by_id(&doc, "target");
        assert(!doc.nodes[target].xml_attributes);
        const sb_attr *a = doc.nodes[target].attributes;
        const char *names[] = {"id", "data-foo", "data-foo", "disabled", "empty", "class", "class"};
        const char *values[] = {"target", "A&B", "second", "", "", "x", "y"};
        for (size_t k = 0; k < sizeof names / sizeof names[0]; ++k) {
            assert(a && !strcmp(a->name, names[k]) && !strcmp(a->value, values[k]));
            if (k == 5) assert(a->value == doc.nodes[target].classes);
            a = a->next;
        }
        assert(!a && !strcmp(doc.nodes[target].classes, "x"));
        a = doc.nodes[0].attributes;
        assert(a && !strcmp(a->name, "data-root") && !strcmp(a->value, "one"));
        assert(a->next && !strcmp(a->next->value, "two") && !a->next->next);
        a = doc.nodes[find(&doc, "body")].attributes;
        assert(a && !strcmp(a->name, "x") && !strcmp(a->value, "a"));
        assert(a->next && !strcmp(a->next->value, "b") && !a->next->next);
        sb_release(&doc.arena);
    }
    {
        /* Repeated wrapper tags merge attributes; the first id, class, and
         * style agree with the first entries used by attribute selectors. */
        const char *wrappers = "<html id=first class='' style='color:red'>"
            "<html id=second class=later style='color:blue'>"
            "<body id=body1 class=one style='color:green'>"
            "<body id=body2 class=two style='color:blue'>";
        doc = document(&view, wrappers, strlen(wrappers));
        const sb_node *root = &doc.nodes[0], *body_node = &doc.nodes[find(&doc, "body")];
        assert(!strcmp(root->id, "first") && !strcmp(root->classes, "") &&
               !strcmp(root->inline_css, "color:red"));
        assert(!strcmp(body_node->id, "body1") && !strcmp(body_node->classes, "one") &&
               !strcmp(body_node->inline_css, "color:green"));
        assert(root->id == root->attributes->value &&
               root->classes == root->attributes->next->value &&
               root->inline_css == root->attributes->next->next->value);
        assert(body_node->id == body_node->attributes->value &&
               body_node->classes == body_node->attributes->next->value &&
               body_node->inline_css == body_node->attributes->next->next->value);
        assert(!sb_style_document(&doc));
        assert(doc.nodes[0].style.color == 0xff0000 &&
               doc.nodes[find(&doc, "body")].style.color == 0x008000);
        sb_release(&doc.arena);
    }
    {
        /* Retained unknown attributes are charged to the view memory limit. */
        sb_view limited_view = {0};
        limited_view.limits = sb_default_limits();
        limited_view.limits.memory_bytes = 65536;
        sb_document limited = {0};
        limited.arena.view = &limited_view;
        char many[5000];
        size_t used = 0;
        memcpy(many, "<div", 4); used = 4;
        for (int k = 0; k < 1500; ++k) { memcpy(many + used, " x", 2); used += 2; }
        memcpy(many + used, "></div>", 7); used += 7;
        assert(sb_parse(&limited, (const unsigned char *)many, used) == -1);
        sb_release(&limited.arena);
        assert(limited_view.used == 0);
    }
    doc = document(&view, "", 0);
    assert(find(&doc, "head") && find(&doc, "body"));
    sb_release(&doc.arena);
    {
        sb_document limited = {0};
        limited.arena.view = &view;
        view.limits.depth = 3;
        assert(sb_parse(&limited, (const unsigned char *)"<div><span>x</span></div>", 25) == -1);
        sb_release(&limited.arena);
        assert(view.used == 0);
    }
    puts("HTML parser tests passed");
    return 0;
}
