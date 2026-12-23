#include "core/internal.h"
#include <srvr_browser/site.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 8, size, 4};
}

static sb_request take(sb_site *s, const char *path, unsigned hop) {
    sb_request r;
    assert(sb_site_next(s, &r) == 1);
    assert(!strcmp(path, r.path) && r.hop == hop);
    return r;
}

static int deliver(sb_site *s, const sb_request *r, const char *type, const char *body) {
    return sb_site_respond(s, r, 200, type, NULL, body, strlen(body));
}

static void cancelled(void *ctx, const sb_request *r) {
    unsigned *count = ctx;
    ++*count;
    assert(r->kind == SB_HTML && r->hop == 1);
}

static void verify_navigation(sb_site *s, sb_view *v) {
    char url[3200];
    sb_request r, next, sheet, image;
    const char *page = "<title>Arrival</title><link rel=stylesheet href='paper.css'>"
        "<body><p>Before</p><p id=after>Landing</p><img src='/badge.bmp' alt='Badge'></body>";
    assert(sb_site_open(s, "start#after", 0) == 1);
    r = take(s, "start", 0);
    assert(!sb_site_request_url(s, &r, url, sizeof url));
    assert(!strcmp(url, "https://127.0.0.1:8443/start"));
    assert(sb_site_complete(s, &r, page, strlen(page)) == -1);
    assert(sb_site_respond(s, &r, 301, NULL, "/book/page%20one", NULL, 0) == 1);
    assert(sb_site_request_url(s, &r, url, sizeof url) == -1);
    next = take(s, "book/page one", 1);
    assert(deliver(s, &r, "text/html", "late") == 2);
    assert(!sb_site_request_url(s, &next, url, sizeof url));
    assert(!strcmp(url, "https://127.0.0.1:8443/book/page%20one"));
    assert(deliver(s, &next, "Text/HTML; Charset=\"UTF-8\"", page) == 1);
    sheet = take(s, "book/paper.css", 0);
    image = take(s, "badge.bmp", 0);
    assert(!sb_site_next(s, &next));
    assert(sb_site_respond(s, &sheet, 307, NULL, "../style.css", "", 0) == 1);
    next = take(s, "style.css", 1);
    assert(sb_site_respond(s, &image, 308, NULL, "file:///tmp/x", NULL, 0) == 1);
    assert(deliver(s, &image, "image/bmp", "late") == 2);
    assert(deliver(s, &sheet, "text/css", "p {color:red}") == 2);
    assert(deliver(s, &next, "text/css; charset=utf-8", "p {color:#123456}") == 0);
    assert(!strcmp(sb_site_path(s), "book/page one"));
    assert(!sb_site_current_url(s, url, sizeof url));
    assert(!strcmp(url, "https://127.0.0.1:8443/book/page%20one"));
    assert(!strcmp(sb_view_title(v), "Arrival") && strstr(sb_site_message(s), "Image"));
    assert(!sb_view_layout(v, 320));
    assert(sb_site_scroll(s) > 0 && sb_site_scroll(s) == sb_view_fragment_y(v, "#after"));
    assert(strstr(sb_view_text(v), "Badge"));
    size_t p = 0;
    while (p < v->doc.count && (!v->doc.nodes[p].tag || strcmp(v->doc.nodes[p].tag, "p"))) ++p;
    assert(p < v->doc.count && v->doc.nodes[p].style.color == 0x123456);
    assert(!sb_site_can_move(s, -1));
    assert(sb_site_open(s, "next", 12) == 1);
    r = take(s, "book/next", 0);
    assert(sb_site_respond(s, &r, 303, NULL, "/final#end", NULL, 0) == 1);
    r = take(s, "final", 1);
    assert(deliver(s, &r, "text/html", "<p>A</p><p id=end>B</p>") == 0);
    assert(!strcmp(sb_site_path(s), "final") && sb_site_scroll(s) > 0);
    assert(sb_site_history(s, -1, 0) == 1);
    r = take(s, "book/page one", 0);
    assert(!deliver(s, &r, "text/html", "<title>Restored</title><p>Original</p>"));
    assert(sb_site_can_move(s, 1));
}

static void verify_limits(sb_site *s, sb_view *v) {
    const char *types[] = {NULL, "", "text/plain", "text/html+x", "text/html, text/css",
                           "text/html; charset=latin1", "text/html; charset=utf-8; other=x"};
    const char *paths[] = {"file:///etc/hosts", "//127.0.0.1:8443/x",
                           "https://127.0.0.1:8444/x", "http://127.0.0.1:8443/x"};
    sb_request r;
    for (size_t i = 0; i < sizeof types / sizeof *types; ++i) {
        assert(sb_site_open(s, "/mistyped", 0) == 1);
        r = take(s, "mistyped", 0);
        assert(deliver(s, &r, types[i], "<title>Rejected</title>") == -1);
        assert(strstr(sb_site_message(s), "content type"));
    }
    for (size_t i = 0; i < sizeof paths / sizeof *paths; ++i) {
        assert(sb_site_open(s, paths[i], 0) == -1 && !sb_site_next(s, &r));
        assert(sb_site_open(s, "/bounce", 0) == 1);
        r = take(s, "bounce", 0);
        assert(sb_site_respond(s, &r, 302, NULL, paths[i], NULL, 0) == -1);
        assert(!sb_site_next(s, &r));
    }
    assert(sb_site_open(s, "/loop", 0) == 1);
    for (unsigned i = 0; i <= 5; ++i) {
        r = take(s, "loop", i);
        assert(sb_site_respond(s, &r, 302, NULL, "/loop", NULL, 0) == (i < 5 ? 1 : -1));
    }
    assert(strstr(sb_site_message(s), "Too many"));
    unsigned count = 0;
    sb_site_set_cancel_handler(s, cancelled, &count);
    assert(sb_site_open(s, "/slow", 0) == 1);
    r = take(s, "slow", 0);
    assert(sb_site_respond(s, &r, 302, NULL, "/other", NULL, 0) == 1);
    r = take(s, "other", 1);
    assert(sb_site_open(s, "/replacement", 0) == 1 && count == 1);
    assert(deliver(s, &r, "text/html", "late") == 2);
    sb_site_cancel(s);
    assert(count == 1 && !sb_site_next(s, &r));
    sb_site_set_cancel_handler(s, NULL, NULL);
    assert(sb_site_open(s, "/large", 0) == 1);
    r = take(s, "large", 0);
    assert(sb_site_respond(s, &r, 200, "text/html", NULL, "x", r.limit + 1) == -1);
    assert(sb_site_can_move(s, 1) && !strcmp(sb_view_title(v), "Restored"));
    assert(!strcmp(sb_site_path(s), "book/page one"));
}

static void verify_subresources(sb_site *s, sb_view *v) {
    const char *blocked = "<title>Local references denied</title>"
        "<link rel=stylesheet href='file:///private/blocked.css'>"
        "<img src='https://127.0.0.1:8444/tile.bmp' alt='Blocked'>";
    sb_request r;
    assert(sb_site_open(s, "/blocked", 0) == 1);
    r = take(s, "blocked", 0);
    assert(!deliver(s, &r, "text/html", blocked));
    assert(!sb_site_next(s, &r) && strstr(sb_site_message(s), "Image"));
    assert(strstr(sb_view_text(v), "Blocked"));

    const char *linked = "<title>Resources</title><link rel=stylesheet href='style.css'>"
        "<img src='tile.bmp' alt='Missing'>";
    assert(sb_site_open(s, "/resources", 0) == 1);
    r = take(s, "resources", 0);
    assert(deliver(s, &r, "text/html", linked) == 1);
    sb_request css = take(s, "style.css", 0);
    sb_request bmp = take(s, "tile.bmp", 0);
    assert(deliver(s, &css, "text/html", "body { color: red }") == 1);
    assert(!strcmp(sb_view_title(v), "Local references denied"));
    assert(strstr(sb_site_message(s), "Stylesheet"));
    assert(!deliver(s, &bmp, "text/plain", "wrong image"));
    assert(!strcmp(sb_view_title(v), "Resources") && strstr(sb_site_message(s), "Image"));

    /* A navigation can be replaced after the candidate HTML has parsed. */
    assert(sb_site_reload(s, 0) == 1);
    r = take(s, "resources", 0);
    assert(deliver(s, &r, "text/html", linked) == 1);
    css = take(s, "style.css", 0);
    bmp = take(s, "tile.bmp", 0);
    assert(sb_site_open(s, "/winner", 0) == 1);
    r = take(s, "winner", 0);
    assert(deliver(s, &css, "text/css", "p {color:red}") == 2);
    assert(!deliver(s, &r, "text/html", "<title>Winner</title><p>New</p>"));
    assert(sb_site_respond(s, &bmp, SB_HTTPS_TOO_LARGE, NULL, NULL, NULL, 0) == 2);
    assert(!strcmp(sb_view_title(v), "Winner") && !*sb_site_message(s));
}

int main(void) {
    sb_view *v = sb_view_create(measure, NULL, NULL);
    sb_site *s = sb_site_create_loopback(v, 8443);
    assert(s && sb_site_https_port(s) == 8443);
    assert(!sb_site_create_loopback(v, 0) && !sb_site_create_loopback(v, 65536));
    verify_navigation(s, v);
    verify_limits(s, v);
    verify_subresources(s, v);
    sb_site_destroy(s);
    s = sb_site_create(v);
    assert(!sb_site_https_port(s));
    assert(sb_site_open(s, "https://127.0.0.1:8443/x", 0) == -1);
    assert(sb_site_open(s, "index.html", 0) == 1);
    sb_request r = take(s, "index.html", 0);
    char url[3200];
    assert(sb_site_request_url(s, &r, url, sizeof url) == -1);
    assert(deliver(s, &r, "text/html", "remote") == -1);
    assert(!sb_site_complete(s, &r, "local", 5));
    sb_site_destroy(s);
    sb_view_destroy(v);
    puts("Controlled HTTPS site policy passed");
    return 0;
}
