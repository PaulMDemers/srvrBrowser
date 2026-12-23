#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 0};
}
static sb_view *page(const char *css) {
    static const char *body =
        "<main id=container><section id=one class=marker>"
        "<div><span id=deep class=needle data-test=yes></span>"
        "<span class=concealed style='display:none'></span></div></section>"
        " text <section id=two><b class=tail></b></section>"
        "<aside id=three></aside><p id=empty></p>"
        "<p id=after class=next><span class=target></span></p></main>";
    char html[8192];
    int n = snprintf(html, sizeof html, "<html><head><style>%s</style></head><body>%s</body></html>",
                     css, body);
    assert(n > 0 && (size_t)n < sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, (size_t)n));
    return v;
}
static const sb_style *style(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id)) return &v->doc.nodes[i].style;
    assert(!"missing element");
    return NULL;
}
static void relations(void) {
    sb_view *v = page(
        "#container:has(.needle){width:11px}"
        "#one:has(.marker){max-height:12px}"
        "#one:has(> .needle){max-width:13px}"
        "#one:has(> div > .needle){height:14px}"
        "#one:has(+ section){margin-left:2px}"
        "#one:has(~ aside){margin-right:3px}"
        "#one:has(+ section > b.tail){padding:4px}"
        "#one:has(~ p > .target){border:2px solid red}"
        "#one:has(+ aside){min-width:5px}"
        "#two:has(~ .next){width:9px}"
        "#empty:has(*){height:10px}"
        ":root:has(>body){width:21px}"
        "#one:has(.missing, > div > .needle){min-height:6px}");
    const sb_style *one = style(v, "one"), *two = style(v, "two");
    assert(style(v, "container")->width == 11);
    assert(!one->max_height && !one->max_width && one->height == 14);
    assert(one->margin[3] == 2 && one->margin[1] == 3 && one->padding[0] == 4);
    assert(one->border == 2 && !one->min_width && one->min_height == 6);
    assert(two->width == 9 && !style(v, "empty")->height);
    assert(v->doc.nodes[0].style.width == 21);
    sb_view_destroy(v);
}
static void logical_and_specificity(void) {
    sb_view *v = page(
        "section:has(.needle,#never){background:green}"
        "section.marker{background:blue}"
        "#one:has(:is(.needle,.other)){width:17px}"
        "#one:has(.concealed){max-height:22px}"
        "#one:has(.needle):has(> div):has(+ section){margin-right:8px}"
        "#one:is(:has(> div),.other){height:18px}"
        "#one:not(:has(+ aside)){padding:3px}"
        "#one:has(> div > span:first-child[data-test=yes]){margin-left:5px}"
        "#container:has(> section:not(.marker)){border:4px solid blue}"
        "#empty:not(:has(*)){min-height:7px}"
        "#two:has(+ aside:is(#three,.other)){max-width:19px}");
    const sb_style *one = style(v, "one");
    assert(one->has_background && one->background == 0x008000);
    assert(one->width == 17 && one->height == 18 && one->padding[0] == 3 && one->margin[3] == 5);
    assert(one->max_height == 22 && one->margin[1] == 8);
    assert(style(v, "container")->border == 4 && style(v, "empty")->min_height == 7);
    assert(style(v, "two")->max_width == 19);
    sb_view_destroy(v);
}
static void invalid_arguments(void) {
    sb_view *v = page(
        "#one{width:8px;height:9px}"
        "#one:has(.needle,:unsupported){width:20px}"
        "#one:has(){height:21px}"
        "#one:has(:has(.needle)){padding:10px}"
        "#one:has(:has(.needle)),#two{min-width:30px}"
        "#one:is(:has(:has(.needle)),.marker){max-height:22px}"
        "> #one{max-width:99px}"
        "#one:has(.needle,:unsupported),#two{border:2px solid red}"
        "#one:has(>){margin-left:11px}"
        "#one:has(.needle,){margin-right:12px}"
        "#one:has(:is(:unsupported,.needle)){min-height:13px}");
    const sb_style *one = style(v, "one");
    assert(one->width == 8 && one->height == 9 && !one->padding[0]);
    assert(!one->border && !style(v, "two")->border && !one->margin[3] && !one->margin[1]);
    assert(!one->min_width && !style(v, "two")->min_width && !one->max_width);
    assert(one->max_height == 22 && one->min_height == 13);
    sb_view_destroy(v);
}
/* A leading relative combinator does not consume a compound slot. */
static void relative_limit(void) {
    char selector[1024], html[8192];
    size_t used = 0;
    for (int i = 0; i < 32; ++i) {
        memcpy(selector + used, "> i", 3);
        used += 3;
    }
    selector[used] = 0;
    int n = snprintf(html, sizeof html,
                     "<style>#anchor:has(%s){width:10px}#anchor:has(%s > b){height:11px}</style>"
                     "<div id=anchor>", selector, selector + 3);
    assert(n > 0 && (size_t)n < sizeof html);
    size_t length = (size_t)n;
    for (int i = 0; i < 32; ++i) {
        assert(length + 3 < sizeof html);
        memcpy(html + length, "<i>", 3); length += 3;
    }
    for (int i = 0; i < 32; ++i) {
        assert(length + 4 < sizeof html);
        memcpy(html + length, "</i>", 4); length += 4;
    }
    assert(length + sizeof "</div>" < sizeof html);
    memcpy(html + length, "</div>", sizeof "</div>"); length += sizeof "</div>" - 1;
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length));
    assert(style(v, "anchor")->width == 10 && !style(v, "anchor")->height);
    sb_view_destroy(v);

    memcpy(selector + used, "> i", 4);
    n = snprintf(html, sizeof html, "<style>#anchor:has(%s){width:10px}</style><div id=anchor></div>",
                 selector);
    assert(n > 0 && (size_t)n < sizeof html);
    v = sb_view_create(measure, NULL, NULL);
    assert(v && sb_view_load_html(v, html, (size_t)n) == -1);
    assert(!strcmp(sb_view_error(v), "CSS selector complexity exceeded"));
    sb_view_destroy(v);
}
int main(void) {
    relations();
    logical_and_specificity();
    invalid_arguments();
    relative_limit();
    puts("CSS :has relative selectors passed");
    return 0;
}
