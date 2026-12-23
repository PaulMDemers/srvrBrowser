#include <srvr_browser/site.h>
#include <srvr_browser/srvrui.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char index_html[] =
    "<title>Media</title><link rel=stylesheet href='first.css'>"
    "<style>@media all and (min-width:400px) {p {background-color:#222222}}</style>"
    "<link rel=stylesheet href='second.css'><p><a href='plain.html'>Link</a></p>";
static const char first_css[] =
    "p {background-color:#111111}"
    "@media screen and (min-width:400px) {p {background-color:#101010}}";
static const char second_css[] =
    "@media screen and (min-width:400px) and (max-width:600px) {p {background-color:#333333}}"
    "@media screen and (width:300px), screen and (min-width:700px) {p {background-color:#444444}}";
static const char plain_html[] =
    "<title>Plain</title><style>p {background-color:#abcdef}</style><p>Plain</p>";
static unsigned requests;
static int reverse_stylesheets;

static const char *resource(const sb_request *request) {
    if (!strcmp(request->path, "index.html")) return index_html;
    if (!strcmp(request->path, "first.css")) return first_css;
    if (!strcmp(request->path, "second.css")) return second_css;
    if (!strcmp(request->path, "plain.html")) return plain_html;
    assert(0 && "unexpected request");
    return NULL;
}
/* Dispatch each batch before completing it, then answer in reverse order. */
static void service(sb_site *site) {
    int result = 1;
    while (result == 1) {
        sb_request pending[8];
        size_t count = 0;
        while (count < sizeof pending / sizeof pending[0] && sb_site_next(site, &pending[count])) {
            ++count; ++requests;
        }
        assert(count);
        while (count) {
            const sb_request *r = &pending[--count];
            const char *body = resource(r);
            if (!strcmp(r->path, "second.css")) reverse_stylesheets = 1;
            if (!strcmp(r->path, "first.css")) assert(reverse_stylesheets);
            result = sb_site_complete(site, r, body, strlen(body));
            assert(result == 0 || result == 1);
        }
    }
    assert(result == 0);
}
static void check_background(sb_view *v, int width, uint32_t expected) {
    uint32_t pixels[700 * 40];
    struct desk_canvas canvas;
    assert(width > 0 && width <= 700);
    assert(sb_view_layout(v, width) == 0);
    assert(desk_canvas_init(&canvas, pixels, width, 40, width) == 0);
    assert(sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, width, 40}, 0) == 0);
    assert(pixels[width - 1] == expected);
}
int main(void) {
    sb_view *v = sb_srvrui_create(NULL);
    sb_site *site;
    const char *title, *href;
    size_t link;
    unsigned before;
    sb_request unexpected;
    assert(v);
    site = sb_site_create(v);
    assert(site && sb_site_open(site, "index.html", 0) == 1);
    service(site);
    assert(requests == 3 && reverse_stylesheets);
    assert(!strcmp(sb_site_path(site), "index.html"));
    check_background(v, 450, 0x333333);
    title = sb_view_title(v);
    assert(!strcmp(title, "Media"));
    link = sb_view_focus_next(v, 0);
    assert(link && (href = sb_view_link_href(v, link)) && !strcmp(href, "plain.html"));
    before = requests;
    check_background(v, 300, 0x444444); /* comma branch, exact width */
    check_background(v, 399, 0x111111);
    check_background(v, 400, 0x333333); /* inclusive lower bound */
    check_background(v, 600, 0x333333); /* inclusive upper bound */
    check_background(v, 601, 0x222222); /* embedded sheet after first link */
    check_background(v, 700, 0x444444); /* comma branch, minimum width */
    check_background(v, 450, 0x333333);
    assert(sb_view_set_zoom(v, 150) == 0); /* 450 logical pixels / 1.5 = 300 CSS px */
    check_background(v, 450, 0x444444);
    assert(sb_site_next(site, &unexpected) == 0 && requests == before);
    assert(sb_view_title(v) == title && sb_view_link_href(v, link) == href);
    assert(sb_view_focused_link(v) == link);

    assert(sb_site_open(site, "plain.html", 12) == 1);
    service(site);
    assert(requests == before + 1 && !strcmp(sb_view_title(v), "Plain"));
    check_background(v, 450, 0xabcdef);
    assert(sb_site_history(site, -1, 0) == 1);
    reverse_stylesheets = 0;
    service(site);
    assert(requests == before + 4 && reverse_stylesheets);
    assert(!strcmp(sb_site_path(site), "index.html") && !strcmp(sb_view_title(v), "Media"));
    assert(sb_view_zoom(v) == 150);
    check_background(v, 450, 0x444444);
    assert(sb_view_set_zoom(v, 100) == 0);
    check_background(v, 450, 0x333333);
    assert(sb_site_next(site, &unexpected) == 0 && requests == before + 4);
    sb_site_destroy(site);
    sb_view_destroy(v);
    puts("Media site integration checks passed");
    return 0;
}
