#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static sb_view *base(void) {
    const char *html = "<title>Old</title><p>Original text</p>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    assert(!sb_view_select(view, 0, 8));
    return view;
}
static sb_style_budget budget(size_t amount) {
    return (sb_style_budget){.remaining = amount, .until_poll = SB_STYLE_POLL};
}
static size_t cost(const char *html) {
    sb_view *view = base();
    const size_t allowance = 100000000;
    sb_style_budget work = budget(allowance);
    view->style_budget = &work;
    assert(!sb_view_load_html(view, html, strlen(html)));
    assert(work.remaining < allowance);
    size_t used = allowance - work.remaining;
    view->style_budget = NULL;
    sb_view_destroy(view);
    return used;
}
static void boundary(const char *html) {
    size_t used = cost(html);
    sb_view *view = base();
    sb_style_budget exact = budget(used);
    view->style_budget = &exact;
    assert(!sb_view_load_html(view, html, strlen(html)) && exact.remaining == 0);
    view->style_budget = NULL;
    sb_view_destroy(view);

    view = base();
    sb_node *nodes = view->doc.nodes;
    sb_command *commands = view->layout.commands;
    size_t memory = view->used;
    uint64_t parses = view->parses;
    sb_style_budget short_by_one = budget(used - 1);
    view->style_budget = &short_by_one;
    assert(sb_view_load_html(view, html, strlen(html)) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    assert(view->doc.nodes == nodes && view->layout.commands == commands && view->used == memory &&
           view->parses == parses && !strcmp(sb_view_title(view), "Old") &&
           strstr(sb_view_text(view), "Original text"));
    size_t selection_length;
    assert(sb_view_selection(view, &selection_length) && selection_length == 8);
    sb_style_budget zero = budget(0);
    view->style_budget = &zero;
    assert(sb_view_load_html(view, html, strlen(html)) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    assert(view->doc.nodes == nodes && view->layout.commands == commands && view->used == memory);
    view->style_budget = NULL;
    assert(!sb_view_load_html(view, html, strlen(html)));
    sb_view_destroy(view);
}
static bool stop(void *context) {
    ++*(unsigned *)context;
    return true;
}
static void cancellation(const char *sheet) {
    char html[24000];
    size_t used = (size_t)snprintf(html, sizeof html, "<style>%s</style>", sheet);
    assert(used < sizeof html);
    for (int i = 0; i < 600; ++i) {
        int n = snprintf(html + used, sizeof html - used, "<p class='entry'>item</p>");
        assert(n > 0 && (size_t)n < sizeof html - used);
        used += (size_t)n;
    }
    sb_view *view = base();
    sb_node *nodes = view->doc.nodes;
    sb_command *commands = view->layout.commands;
    size_t memory = view->used;
    unsigned polls = 0;
    sb_style_budget work = budget(100000000);
    work.cancelled = stop;
    work.context = &polls;
    view->style_budget = &work;
    assert(sb_view_load_html(view, html, used) == -1);
    assert(polls == 1 && 100000000 - work.remaining >= SB_STYLE_POLL);
    assert(!strcmp(sb_view_error(view), "CSS matching cancelled"));
    assert(view->doc.nodes == nodes && view->layout.commands == commands && view->used == memory &&
           strstr(sb_view_text(view), "Original text"));
    view->style_budget = NULL;
    assert(!sb_view_load_html(view, html, used));
    sb_view_destroy(view);
}
static void media_reflow(void) {
    const char *html = "<style>@media (max-width:250px){p,div{font-size:20px;color:#123456}}"
                       "@media (min-width:251px){p{font-size:16px}}</style>"
                       "<div><p>Responsive text</p></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    assert(!sb_view_select(view, 0, 5));
    sb_node *nodes = view->doc.nodes;
    sb_command *commands = view->layout.commands;
    size_t memory = view->used;
    uint64_t reflows = view->reflows;
    int height = sb_view_height(view);
    sb_style_budget zero = budget(0);
    view->style_budget = &zero;
    assert(sb_view_layout(view, 180) == -1);
    assert(!strcmp(sb_view_error(view), "CSS work limit exceeded"));
    assert(view->doc.nodes == nodes && view->layout.commands == commands && view->used == memory &&
           view->layout.width == 320 && view->reflows == reflows && sb_view_height(view) == height &&
           strstr(sb_view_text(view), "Responsive text"));
    size_t selection_length;
    assert(sb_view_selection(view, &selection_length) && selection_length == 5);
    view->style_budget = NULL;
    assert(!sb_view_layout(view, 180) && view->layout.width == 180);
    sb_view_destroy(view);
}
static void structural_budget(const char *prefix) {
    char small[12000], large[24000];
    size_t used = (size_t)snprintf(large, sizeof large, "%s", prefix);
    assert(used < sizeof large);
    for (int i = 0; i < 500; ++i) {
        int n = snprintf(large + used, sizeof large - used, "<div></div>");
        assert(n > 0 && (size_t)n < sizeof large - used);
        used += (size_t)n;
        if (i == 249) {
            assert(used + sizeof "</main>" < sizeof small);
            memcpy(small, large, used);
            memcpy(small + used, "</main>", sizeof "</main>");
        }
    }
    assert(used + sizeof "</main>" < sizeof large);
    memcpy(large + used, "</main>", sizeof "</main>");
    size_t small_cost = cost(small), large_cost = cost(large);
    assert(large_cost > small_cost && large_cost < small_cost * 3);
    boundary(small);
}
static void interrupted_restyle(const char *html) {
    sb_view *view = base();
    assert(!sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    size_t box = 0;
    while (box < view->doc.count && strcmp(view->doc.nodes[box].id, "box")) ++box;
    assert(box < view->doc.count && strstr(sb_view_text(view), "Two"));
    size_t memory = view->used;
    const sb_command *commands = view->layout.commands;
    unsigned polls = 0;
    sb_style_budget work = budget(10000);
    work.until_poll = 4;
    work.cancelled = stop;
    work.context = &polls;
    view->style_budget = &work;
    assert(sb_document_update(view, box, "active", NULL) == -1 && polls == 1);
    assert(!strcmp(sb_view_error(view), "CSS matching cancelled"));
    assert(view->used == memory && view->layout.commands == commands);
    assert(!*view->doc.nodes[box].classes && strstr(sb_view_text(view), "Two"));
    view->style_budget = NULL;
    assert(!sb_document_update(view, box, "active", NULL));
    assert(!strcmp(view->doc.nodes[box].classes, "active") && !strstr(sb_view_text(view), "Two"));
    sb_view_destroy(view);
}
static void attribute_budget(void) {
    /* A long run of near-matches must still charge the optional work
     * counter and grow proportionally to the number of source bytes. */
    char run[8193], page[9000];
    memset(run, 'a', sizeof run - 1);
    run[sizeof run - 1] = 0;
    const char *format = "<style>[data-key*='aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab' i]"
                         "{color:red}</style><div data-key='%sB'></div>";
    assert(snprintf(page, sizeof page, format, run) > 0);
    size_t large = cost(page);
    boundary(page);
    run[4096] = 0;
    assert(snprintf(page, sizeof page, format, run) > 0);
    size_t small = cost(page);
    assert(large > small && large < 3 * small);
    boundary("<style>[data-k~='two'][data-v$=end]{color:red}</style>"
             "<div data-k='one two' data-v='begin-end'></div>");
}
int main(void) {
    const char *simple = "<style>p{color:#123456}</style><div><div><p>x</p></div></div>";
    const char *grouped = "<style>p,span,div{color:#123456}</style><div><div><p>x</p></div></div>";
    const char *ancestors = "<style>div div p{color:#123456}</style><div><div><p>x</p></div></div>";
    const char *declarations = "<style>p{color:#123456;background-color:#abcdef;font-size:20px;padding:1px}</style>"
                               "<div><div><p>x</p></div></div>";
    assert(cost(grouped) > cost(simple));
    assert(cost(ancestors) > cost(simple));
    assert(cost(declarations) > cost(simple));
    boundary(grouped);
    boundary(ancestors);
    boundary(declarations);

    char name[193], short_id[512], long_id[1024], short_class[512], long_class[1024];
    memset(name, 'a', sizeof name - 1);
    name[sizeof name - 1] = 0;
    assert(snprintf(short_id, sizeof short_id, "<style>#a{color:#123456}</style><p id='a'>x</p>") > 0);
    assert(snprintf(long_id, sizeof long_id, "<style>#%s{color:#123456}</style><p id='%s'>x</p>", name, name) > 0);
    assert(snprintf(short_class, sizeof short_class, "<style>.needle{color:#123456}</style><p class='a needle'>x</p>") > 0);
    assert(snprintf(long_class, sizeof long_class, "<style>.needle{color:#123456}</style><p class='%s needle'>x</p>", name) > 0);
    assert(cost(long_id) > cost(short_id));
    assert(cost(long_class) > cost(short_class));
    boundary(long_id);
    boundary(long_class);
    cancellation("p,div,span,section,article,aside,h1,h2{color:#123456}");
    cancellation(".entry ~ p + p ~ p + p{color:red}");
    media_reflow();
    structural_budget("<style>div:first-child,div:last-child,div:empty,"
                      "div:nth-of-type(2n+1){color:red}</style><main>");
    structural_budget("<style>main > div ~ div + div ~ div + div, div + div{color:red}"
                      "</style><main>");
    interrupted_restyle("<style>.active + div ~ p{display:none}</style>"
                        "<div id=box><span>One</span></div><div></div><p>Two</p>");
    interrupted_restyle("<style>:is(.active + div ~ p):not(:where(.hidden)){display:none}</style>"
                        "<div id=box><span>One</span></div><div></div><p>Two</p>");
    boundary("<style>:is(:link, :visited):not(.void){color:green}</style>"
             "<a title='sample' href=''>Link</a>");
    interrupted_restyle("<style>body:has(> .active + div ~ p) > p{display:none}</style>"
                        "<div id=box><span>One</span></div><div></div><p>Two</p>");
    structural_budget("<style>main:has(> div + div ~ div:nth-child(odd))"
                      " div:has(~ div + div){color:red}</style><main>");
    cancellation("p:has(+ .entry ~ p + p, ~ :is(p,div) span){color:red}");
    boundary("<style>main:not(:has(> p + p)):has(a:any-link){color:green}</style>"
             "<main><p><a href=''>Link</a></p></main>");
    structural_budget("<style>div:nth-last-child(2n+1 of div, div + div)"
                      ":nth-child(-n+40 of :not([hidden])){color:green}</style><main>");
    cancellation("p:nth-child(odd of .entry, :has(+ p)){color:red}");
    attribute_budget();
    boundary("<style>p:is([class*=ent], #missing):not(:where(div > p + p))"
             "{color:green}</style><div><p class=entry>x</p><p>y</p></div>");
    structural_budget("<style>main > :is(div ~ div, :where(main div + div))"
                      ":not(:nth-of-type(3n)){color:red}</style><main>");
    cancellation(":not(:is(.entry ~ p, p + p)):where(p, div){color:green}");
    cancellation("p[class^=en][class$=try][class*=tr]{color:green}");
    puts("CSS budget tests passed");
    return 0;
}
