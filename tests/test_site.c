#include "core/internal.h"
#include <assert.h>
#include <srvr_browser/site.h>
#include <stdio.h>
#include <string.h>

static const char index_html[] =
    "<title>Index</title><link rel=stylesheet href='one.css'>"
    "<style>p {color:#222222; padding:2px}</style>"
    "<link rel='alternate STYLESHEET' href='two.css'>"
    "<link rel=stylesheet href='three.css'>"
    "<body><p>Home</p><p><a href='notes/page.html'>Next</a></p>"
    "<p>one<br>two<br>three<br>four<br>five<br>six<br>seven<br>eight</p>"
    "<p id=section>Section</p><img src='missing.bmp' alt='Image unavailable'></body>";
static const char next_html[] =
    "<title>Second</title><body><p><a href='../index.html'>Home</a></p>"
    "<p>one<br>two<br>three<br>four<br>five<br>six</p><p id=end>End</p></body>";
static int version;
static void cancel_request(void *context, const sb_request *request) {
    sb_request *canceled = context;
    *canceled = *request;
}

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}
static const char *provide(const sb_request *r) {
    if (!strcmp(r->path, "index.html"))
        return index_html;
    if (!strcmp(r->path, "notes/page.html"))
        return next_html;
    if (!strcmp(r->path, "one.css"))
        return "p {color:#111111; padding:1px}";
    if (!strcmp(r->path, "two.css"))
        return "p {color:#333333; padding:3px}";
    if (!strcmp(r->path, "three.css"))
        return version ? "p {color:#556677}" : "p {color:#445566}";
    return NULL;
}
/* The provider first dispatches all available requests, then replies in reverse order. */
static int service(sb_site *site) {
    sb_request requests[70];
    int result = 1;
    while (result == 1) {
        size_t n = 0;
        while (n < sizeof(requests) / sizeof(requests[0]) && sb_site_next(site, &requests[n]))
            n++;
        assert(n);
        while (n) {
            sb_request *r = &requests[--n];
            const char *data = provide(r);
            result = sb_site_complete(site, r, data, data ? strlen(data) : 0);
            assert(result == 0 || result == 1);
        }
    }
    return result;
}
static size_t find_node(const sb_view *view, const char *tag) {
    for (size_t i = 0; i < view->doc.count; ++i)
        if (view->doc.nodes[i].tag && !strcmp(view->doc.nodes[i].tag, tag))
            return i;
    return 0;
}
static int has_text(const sb_view *view, const char *text) {
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *c = &view->layout.commands[i];
        if (c->op == SB_TEXT && c->text && strstr(c->text, text))
            return 1;
    }
    return 0;
}
int main(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v);
    sb_site *site = sb_site_create(v);
    assert(site);
    assert(sb_site_open(site, "index.html", 0) == 1 && service(site) == 0);
    assert(!strcmp(sb_site_path(site), "index.html"));
    assert(!strcmp(sb_view_title(v), "Index"));
    assert(sb_view_layout(v, 200) == 0);
    size_t p = find_node(v, "p"), image = find_node(v, "img");
    assert(p && image && v->doc.nodes[p].style.color == 0x445566);
    assert(v->doc.nodes[p].style.padding[0] == 3);
    assert(!v->doc.nodes[image].pixels && has_text(v, "Image"));
    assert(strstr(sb_site_message(site), "Image"));

    int section = sb_view_fragment_y(v, "#section");
    assert(section > 0);
    unsigned parses = v->parses;
    assert(sb_site_open(site, "./index.html#section", 17) == 0);
    assert(v->parses == parses);
    assert(sb_site_scroll(site) == section && sb_site_can_move(site, -1));
    assert(sb_site_history(site, -1, 39) == 0 && sb_site_scroll(site) == 17);
    assert(sb_site_history(site, 1, 18) == 0 && sb_site_scroll(site) == 39);
    assert(sb_site_open(site, "notes/page.html", 45) == 1 && service(site) == 0);
    assert(!strcmp(sb_view_title(v), "Second") && !strcmp(sb_site_path(site), "notes/page.html"));
    assert(sb_site_history(site, -1, 52) == 1 && service(site) == 0);
    assert(!strcmp(sb_view_title(v), "Index") && sb_site_scroll(site) == 45);
    assert(sb_site_history(site, 1, 46) == 1 && service(site) == 0);
    assert(!strcmp(sb_view_title(v), "Second") && sb_site_scroll(site) == 52);
    assert(sb_site_history(site, -1, 53) == 1 && service(site) == 0);
    version = 1;
    assert(sb_site_reload(site, 31) == 1 && service(site) == 0);
    p = find_node(v, "p");
    assert(v->doc.nodes[p].style.color == 0x556677 && sb_site_scroll(site) == 31);

    /* A new navigation cancels outstanding work; a late reply cannot alter it. */
    assert(sb_site_open(site, "notes/page.html", 31) == 1);
    sb_request old, canceled = {0};
    sb_site_set_cancel_handler(site, cancel_request, &canceled);
    assert(sb_site_next(site, &old) == 1);
    assert(sb_site_open(site, "index.html", 31) == 1);
    assert(old.id == canceled.id && old.generation == canceled.generation);
    assert(sb_site_complete(site, &old, next_html, strlen(next_html)) == 2);
    assert(service(site) == 0 && !strcmp(sb_view_title(v), "Index"));
    assert(sb_site_complete(site, &old, next_html, strlen(next_html)) == 2);
    assert(sb_site_open(site, "missing.html", 31) == 1);
    sb_request missing;
    assert(sb_site_next(site, &missing) == 1);
    assert(sb_site_complete(site, &missing, NULL, 0) == -1);
    assert(!strcmp(sb_site_path(site), "index.html") && !strcmp(sb_view_title(v), "Index"));
    assert(sb_site_open(site, "../outside.html", 31) == -1);
    assert(!strcmp(sb_site_path(site), "index.html") && !strcmp(sb_view_title(v), "Index"));
    assert(sb_site_open(site, "notes/page.html", 31) == 1);
    sb_request limited;
    assert(sb_site_next(site, &limited) == 1);
    assert(sb_site_complete(site, &limited, "x", limited.limit + 1) == -1);
    assert(strstr(sb_site_message(site), "limit") && !strcmp(sb_view_title(v), "Index"));

    /* The per-page resource count has an exact boundary; crossing it must
     * fail the candidate instead of silently dropping the final resource. */
    char many[8192];
    size_t used = (size_t)snprintf(many, sizeof(many), "<title>Cap</title><head>");
    for (int i = 0; i < 64; ++i) {
        int written =
            snprintf(many + used, sizeof(many) - used, "<link rel=stylesheet href=one.css>");
        assert(written > 0 && (size_t)written < sizeof(many) - used);
        used += (size_t)written;
    }
    assert(sb_site_open(site, "cap.html", 31) == 1);
    sb_request cap;
    assert(sb_site_next(site, &cap) == 1);
    assert(sb_site_complete(site, &cap, many, used) == 1);
    assert(service(site) == 0 && !strcmp(sb_view_title(v), "Cap"));
    int written = snprintf(many + used, sizeof(many) - used, "<link rel=stylesheet href=one.css>");
    assert(written > 0 && (size_t)written < sizeof(many) - used);
    used += (size_t)written;
    assert(sb_site_open(site, "too-many.html", 0) == 1);
    assert(sb_site_next(site, &cap) == 1);
    assert(sb_site_complete(site, &cap, many, used) == -1);
    assert(strstr(sb_site_message(site), "limit") && !strcmp(sb_view_title(v), "Cap"));

    sb_site_destroy(site);
    sb_view_destroy(v);
    v = sb_view_create(measure, NULL, NULL);
    site = sb_site_create(v);
    assert(sb_site_open(site, "index.html#section", 0) == 1 && service(site) == 0);
    assert(!sb_view_layout(v, 200) && sb_site_scroll(site) == section);
    sb_site_destroy(site);
    sb_view_destroy(v);
    {
        /* A history entry retains its reading line through zoom and reflow. */
        sb_scroll_position saved;
        const char *section_text;
        size_t section_offset;
        int before, after;
        v = sb_view_create(measure, NULL, NULL);
        site = sb_site_create(v);
        assert(v && site);
        assert(sb_site_open(site, "index.html", 0) == 1 && service(site) == 0);
        assert(sb_view_layout(v, 200) == 0);
        section_text = strstr(sb_view_text(v), "Section");
        assert(section_text);
        section_offset = (size_t)(section_text - sb_view_text(v));
        before = sb_view_text_y(v, section_offset) + 3;
        assert(before > 3);
        saved = sb_view_capture_scroll(v, before);
        assert(saved.line_y >= 0 && saved.text_offset != SIZE_MAX);
        assert(sb_site_open(site, "notes/page.html", before) == 1 && service(site) == 0);
        assert(sb_view_set_zoom(v, 150) == 0);
        assert(sb_view_layout(v, 120) == 0);
        assert(sb_site_history(site, -1, 0) == 1 && service(site) == 0);
        after = sb_site_scroll(site);
        assert(after == sb_view_restore_scroll(v, saved));
        assert(after != before);
        assert(sb_view_text_y(v, saved.text_offset) >= 0);
        assert(after == sb_view_text_y(v, saved.text_offset) +
                            (saved.offset - saved.line_y) * 150 / 100);
        /* Reload captures the current position before replacing the document. */
        assert(sb_site_reload(site, after) == 1 && service(site) == 0);
        assert(sb_site_scroll(site) == after);
        sb_site_destroy(site);
        sb_view_destroy(v);
    }
    {
        const char inert[] = "<p>Readable static content</p>"
                             "<script defer src='app.js'></script>";
        sb_request request, extra;
        v = sb_view_create(measure, NULL, NULL);
        site = sb_site_create(v);
        assert(v && site && sb_site_open(site, "inert.html", 0) == 1);
        assert(sb_site_next(site, &request) == 1 && !strcmp(request.path, "inert.html"));
        assert(sb_site_complete(site, &request, inert, strlen(inert)) == 0);
        assert(!sb_site_next(site, &extra));
        assert(!sb_view_layout(v, 200) && has_text(v, "Readable"));
        assert(!find_node(v, "script"));
        sb_site_destroy(site);
        sb_view_destroy(v);
    }
    puts("Site integration tests passed");
    return 0;
}
