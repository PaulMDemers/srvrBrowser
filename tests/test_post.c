#include "core/internal.h"
#include <assert.h>
#include <srvr_browser/site.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t by_id(const sb_view *v, const char *id) {
    for (size_t i = 0; i < v->doc.count; ++i)
        if (!strcmp(v->doc.nodes[i].id, id))
            return i;
    assert(!"node not found");
    return 0;
}
static void open_form(sb_site *s, sb_view *v, const char *html) {
    sb_request req;
    const char *body = (const char *)1;
    size_t length = 9;
    assert(sb_site_open(s, "/form", 0) == 1 && sb_site_next(s, &req));
    assert(sb_site_request_post(s, &req, &body, &length) == 0 && !body && !length);
    assert(sb_site_respond(s, &req, 200, "text/html", NULL, html, strlen(html)) == 0);
    assert(!sb_view_layout(v, 320));
}
static sb_request post(sb_site *s, size_t submitter) {
    sb_request req;
    assert(sb_site_submit(s, submitter, 7) == 1);
    assert(sb_site_next(s, &req) == 1 && req.kind == SB_HTML && req.hop == 0);
    return req;
}
typedef struct {
    const char *borrowed;
    size_t length;
    int called;
    char body[128];
} cancellation;
static void canceled(void *context, const sb_request *request) {
    cancellation *c = context;
    (void)request;
    assert(c->borrowed && c->length < sizeof(c->body));
    memcpy(c->body, c->borrowed, c->length);
    c->body[c->length] = 0;
    ++c->called;
}
typedef struct {
    sb_site *site;
    size_t button;
    int called;
} reentry;
static unsigned in_event(void *context, const sb_view *v, const sb_event *event) {
    reentry *r = context;
    (void)v;
    if (!r->called && event->type == SB_CLICK) {
        const char *before = sb_site_message(r->site);
        assert(!*before && sb_site_submit(r->site, r->button, 0) == -1);
        assert(!*sb_site_message(r->site));
        ++r->called;
    }
    return 0;
}
static void required_post(void) {
    const char *html =
        "<form action='/send' method=post><input id=field name=q required>"
        "<button id=go>Send</button><button id=draft formnovalidate>Draft</button></form>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    sb_site *s = sb_site_create_loopback(v, 4433);
    assert(v && s);
    open_form(s, v, html);
    size_t go = by_id(v, "go"), draft = by_id(v, "draft");
    sb_request request;
    assert(sb_view_activate(v, go) == SB_INVALID_FORM);
    assert(sb_site_submit(s, go, 0) == -1 && !sb_site_next(s, &request));
    assert(sb_view_activate(v, draft) == SB_SUBMIT_FORM);
    request = post(s, draft);
    size_t length;
    const char *body;
    assert(sb_site_request_post(s, &request, &body, &length) == 1);
    assert(length == 2 && !memcmp(body, "q=", 2));
    sb_site_cancel(s);
    assert(!sb_view_focus(v, by_id(v, "field")) && !sb_view_field_insert(v, "ridge"));
    assert(sb_view_activate(v, go) == SB_SUBMIT_FORM);
    request = post(s, go);
    assert(sb_site_request_post(s, &request, &body, &length) == 1);
    assert(length == 7 && !memcmp(body, "q=ridge", 7));
    sb_site_destroy(s);
    sb_view_destroy(v);
}
static void length_post(void) {
    const char *html = "<form action='/send' method=post>"
        "<input id=field name=q minlength=3 maxlength=4>"
        "<button id=go>Send</button><button id=skip formnovalidate>Skip</button></form>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    sb_site *s = sb_site_create_loopback(v, 4433);
    assert(v && s);
    open_form(s, v, html);
    size_t field = by_id(v, "field"), go = by_id(v, "go"), skip = by_id(v, "skip");
    assert(!sb_view_focus(v, field) && !sb_view_field_insert(v, "😀"));
    assert(sb_view_value_too_short(v, field));
    sb_request req;
    assert(sb_site_submit(s, go, 0) == -1 && !sb_site_next(s, &req));
    req = post(s, skip);
    const char *body;
    size_t length;
    assert(sb_site_request_post(s, &req, &body, &length) == 1 &&
           length == strlen("q=%F0%9F%98%80") && !memcmp(body, "q=%F0%9F%98%80", length));
    sb_site_cancel(s);
    assert(!sb_view_field_insert(v, "abc"));
    assert(sb_view_value_too_long(v, field));
    assert(sb_site_submit(s, go, 0) == -1 && !sb_site_next(s, &req));
    assert(!sb_view_field_select(v, 0, strlen(sb_view_field_value(v, field))) &&
           !sb_view_field_insert(v, "Sam"));
    req = post(s, go);
    assert(sb_site_request_post(s, &req, &body, &length) == 1 && length == 5 &&
           !memcmp(body, "q=Sam", length));
    sb_site_destroy(s);
    sb_view_destroy(v);
}
int main(void) {
    required_post();
    length_post();
    const char *html =
        "<title>Form</title><form action='/send' method=post>"
        "<input id=field name=q value=one><button id=go name=go value=yes>Send</button></form>";
    const char *receipt = "<title>Receipt</title><p>Done</p>";
    sb_view *v = sb_view_create(measure, NULL, NULL);
    sb_site *s = sb_site_create_loopback(v, 4433);
    sb_request req, follow, old;
    const char *body;
    size_t length, field, button, used;
    assert(v && s);
    assert(sb_site_submit(s, 1, 0) == -1);
    open_form(s, v, html);
    field = by_id(v, "field");
    button = by_id(v, "go");
    reentry guard = {.site = s, .button = button};
    sb_view_set_event_handler(v, in_event, &guard);
    assert(sb_view_activate(v, button) == SB_SUBMIT_FORM && guard.called == 1);
    sb_view_set_event_handler(v, NULL, NULL);
    used = v->used;
    req = post(s, button);
    assert(sb_site_request_post(s, &req, &body, &length) == 1 && length == strlen("q=one&go=yes"));
    assert(!memcmp(body, "q=one&go=yes", length));
    assert(!sb_view_focus(v, field) && !sb_view_field_select(v, 0, 3) &&
           !sb_view_field_insert(v, "two"));
    assert(!memcmp(body, "q=one&go=yes", length));
    assert(sb_site_submit(s, button, 0) == -1 && !*sb_site_message(s));
    assert(sb_site_request_post(s, &req, &body, &length) == 1 &&
           !memcmp(body, "q=one&go=yes", length));
    cancellation cancel = {.borrowed = body, .length = length};
    sb_site_set_cancel_handler(s, canceled, &cancel);
    sb_site_cancel(s);
    assert(cancel.called == 1 && !strcmp(cancel.body, "q=one&go=yes") && v->used == used);
    assert(sb_site_request_post(s, &req, &body, &length) == -1 && !body && !length);
    sb_site_set_cancel_handler(s, NULL, NULL);
    assert(!strcmp(sb_view_title(v), "Form"));
    {
        size_t budget = v->limits.memory_bytes;
        used = v->used;
        v->limits.memory_bytes = used;
        assert(sb_site_submit(s, button, 0) == -1 && v->used == used);
        assert(*sb_site_message(s) && !strcmp(sb_view_title(v), "Form"));
        v->limits.memory_bytes = budget;
    }
    {
        const int statuses[] = {
            200, 302, 307, 308, SB_HTTPS_TLS, SB_HTTPS_TIMEOUT, SB_HTTPS_FAILED};
        const char *messages[] = {"303", "303", "303", "303", "TLS", "timed out", "failed"};
        for (size_t i = 0; i < sizeof(statuses) / sizeof(statuses[0]); ++i) {
            req = post(s, button);
            assert(sb_site_respond(s, &req, statuses[i], "text/html", "/receipt", "bad", 3) == -1);
            assert(strstr(sb_site_message(s), messages[i]));
            assert(!strcmp(sb_view_title(v), "Form") && !strcmp(sb_site_path(s), "form"));
            assert(sb_site_request_post(s, &req, &body, &length) == -1);
        }
    }
    req = post(s, button);
    assert(sb_site_respond(s, &req, 303, NULL, "https://127.0.0.1:1/receipt", NULL, 0) == -1);
    assert(*sb_site_message(s) && !strcmp(sb_view_title(v), "Form"));
    req = post(s, button);
    assert(sb_site_respond(s, &req, 303, NULL, "/form", NULL, 0) == -1);
    assert(strstr(sb_site_message(s), "receipt") && !strcmp(sb_view_title(v), "Form"));
    req = post(s, button);
    assert(sb_site_respond(s, &req, 303, NULL, "/step", NULL, 0) == 1);
    assert(sb_site_next(s, &follow) == 1 && follow.hop == 1);
    assert(sb_site_request_post(s, &follow, &body, &length) == 0 && !body && !length);
    assert(sb_site_respond(s, &follow, 302, NULL, "/form", NULL, 0) == -1);
    assert(strstr(sb_site_message(s), "receipt") && !strcmp(sb_view_title(v), "Form"));
    req = post(s, button);
    assert(sb_site_submit(s, button, 0) == -1 && !*sb_site_message(s));
    assert(sb_site_respond(s, &req, 303, NULL, "/receipt", NULL, 0) == 1);
    old = req;
    assert(sb_site_next(s, &follow) == 1 && follow.hop == 1);
    assert(sb_site_request_post(s, &old, &body, &length) == -1);
    assert(sb_site_request_post(s, &follow, &body, &length) == 0 && !body && !length);
    assert(sb_site_respond(s, &follow, 200, "text/html", NULL, receipt, strlen(receipt)) == 0);
    assert(!*sb_site_message(s) && !strcmp(sb_view_title(v), "Receipt"));
    assert(sb_site_history(s, -1, 0) == 1 && sb_site_next(s, &req));
    assert(sb_site_request_post(s, &req, &body, &length) == 0);
    assert(sb_site_respond(s, &req, 200, "text/html", NULL, html, strlen(html)) == 0);
    assert(sb_site_history(s, 1, 0) == 1 && sb_site_next(s, &req));
    assert(sb_site_request_post(s, &req, &body, &length) == 0);
    assert(sb_site_respond(s, &req, 200, "text/html", NULL, receipt, strlen(receipt)) == 0);
    assert(sb_site_reload(s, 0) == 1 && sb_site_next(s, &req));
    assert(sb_site_request_post(s, &req, &body, &length) == 0);
    assert(sb_site_respond(s, &req, 200, "text/html", NULL, receipt, strlen(receipt)) == 0);
    {
        const char *invalid[] = {
            "<form><button id=go>Go</button></form>",
            "<form action='' method=post><button id=go>Go</button></form>",
            "<form action='/send?q=1' method=post><button id=go>Go</button></form>",
            "<form action='/send#part' method=post><button id=go>Go</button></form>",
            "<form action='https://example.com/send' method=post><button id=go>Go</button></form>",
            "<form action='/send' method=get><button id=go>Go</button></form>",
            "<form action='/send' method=post enctype='text/plain'><button "
            "id=go>Go</button></form>",
            "<form action='/send' method=post><button id=go disabled>Go</button></form>",
            "<form action='/send' method=post><button id=go "
            "style='display:none'>Go</button></form>",
            "<form action='/send' method=post><button id=go "
            "formaction='/other'>Go</button></form>"};
        for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
            open_form(s, v, invalid[i]);
            button = by_id(v, "go");
            assert(sb_site_submit(s, button, 0) == -1 && *sb_site_message(s));
            assert(!sb_site_next(s, &req));
        }
    }
    {
        /* 21 encoded 1024-byte percent values plus a final plain value
         * exactly reach the request limit; one extra byte must be refused. */
        char *big = malloc(40000);
        size_t at = 0;
        const char *start = "<form action='/send' method=post>";
        const char *prefix = "<input name=x value='";
        const char *last = "<input name=z value='";
        const char *end = "'><button id=go>Go</button></form>";
        size_t final = SB_POST_LIMIT - (21 * (3072 + 2) + 20) - 3;
        assert(big && final < 1024);
        memcpy(big + at, start, strlen(start));
        at += strlen(start);
        for (int i = 0; i < 21; ++i) {
            memcpy(big + at, prefix, strlen(prefix));
            at += strlen(prefix);
            memset(big + at, '%', 1024);
            at += 1024;
            memcpy(big + at, "'>", 2);
            at += 2;
        }
        memcpy(big + at, last, strlen(last));
        at += strlen(last);
        memset(big + at, 'a', final);
        at += final;
        size_t tail = at;
        memcpy(big + at, end, strlen(end) + 1);
        open_form(s, v, big);
        button = by_id(v, "go");
        req = post(s, button);
        assert(sb_site_request_post(s, &req, &body, &length) == 1 && length == SB_POST_LIMIT);
        sb_site_cancel(s);
        big[tail] = 'a';
        memcpy(big + tail + 1, end, strlen(end) + 1);
        open_form(s, v, big);
        button = by_id(v, "go");
        assert(sb_site_submit(s, button, 0) == -1 && strstr(sb_site_message(s), "limit"));
        assert(!sb_site_next(s, &req));
        free(big);
    }
    open_form(s, v, html);
    button = by_id(v, "go");
    assert(sb_site_open(s, "/pending", 0) == 1 && sb_site_next(s, &req));
    {
        char url[3200];
        assert(!*sb_site_message(s));
        assert(sb_site_submit(s, button, 0) == -1 && !*sb_site_message(s));
        assert(!sb_site_request_url(s, &req, url, sizeof(url)) && strstr(url, "/pending"));
        assert(sb_site_request_post(s, &req, &body, &length) == 0);
        assert(!sb_site_respond(s, &req, 200, "text/html", NULL, receipt, strlen(receipt)));
    }
    open_form(s, v, html);
    button = by_id(v, "go");
    assert(!sb_view_load_html(v, html, strlen(html)));
    assert(sb_site_submit(s, button, 0) == -1);
    assert(!strcmp(sb_view_title(v), "Form"));
    sb_site_destroy(s);
    sb_view_destroy(v);
    {
        sb_request local_request;
        sb_view *local_view = sb_view_create(measure, NULL, NULL);
        sb_site *local = sb_site_create(local_view);
        assert(local && sb_site_open(local, "form", 0) == 1 && sb_site_next(local, &local_request));
        assert(!sb_site_complete(local, &local_request, html, strlen(html)) &&
               !sb_view_layout(local_view, 320));
        assert(sb_site_submit(local, by_id(local_view, "go"), 0) == -1);
        assert(!strcmp(sb_view_title(local_view), "Form"));
        sb_site_destroy(local);
        sb_view_destroy(local_view);
    }
    puts("one-shot POST checks passed");
    return 0;
}
