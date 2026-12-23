#include <srvr_browser/view.h>
#include <srvr_browser/version.h>
#include <srvr_browser/accessibility.h>
#include <srvr_browser/site.h>
#ifdef EMBED_UI
#include <srvr_browser/srvrui.h>
#include <vector>
#endif
#ifdef EMBED_CORETEXT
#include <srvr_browser/coretext.h>
#endif
#include <cstdio>
#include <cstring>

static_assert(SB_VERSION_MAJOR == 0 && SB_VERSION_MINOR == 1, "Unexpected SrvrBrowser version");

static sb_metrics measure(void *, int size, const char *text) {
    return {static_cast<int>(std::strlen(text)) * 8, size, 4};
}

static bool check(bool condition, const char *message) {
    if (!condition) std::fprintf(stderr, "%s\n", message);
    return condition;
}

static bool exercise(sb_view *view) {
    const char html[] = "<title>Consumer &amp; Notes</title>"
                        "<style>html,body,p{margin:0;padding:0}</style>"
                        "<h1>Hello</h1><p>World</p>"
                        "<p style='text-align:right'><a href='#next'>Dock&colon; &#71o</a></p>";
    if (!check(view != nullptr, "Could not create a view")) return false;
    const char xhtml[] = "<html xmlns='http://www.w3.org/1999/xhtml'><head>"
                         "<style>div { hei<![CDATA[ght: 23px]]>; }</style></head>"
                         "<body><div/></body></html>";
    if (!check(sb_view_load_xhtml(view, xhtml, sizeof(xhtml) - 1) == 0 &&
               sb_view_layout(view, 128) == 0 && sb_view_height(view) == 23,
               "Could not lay out a static XHTML page with CDATA")) return false;
    if (!check(sb_view_load_html(view, html, sizeof(html) - 1) == 0 &&
               sb_view_layout(view, 128) == 0 && sb_view_height(view) > 0,
               "Could not load and lay out HTML")) return false;
    if (!check(std::strcmp(sb_view_title(view), "Consumer & Notes") == 0 &&
               std::strstr(sb_view_text(view), "Dock: Go") != nullptr,
               "Character references were not decoded")) return false;
    if (!check(sb_view_ax_prepare(view) == 0 && sb_view_ax_count(view) > 1,
               "Could not prepare accessibility")) return false;
    sb_ax_node root = {};
    if (!check(sb_view_ax_at(view, 0, &root) == 0 && root.role == SB_AX_DOCUMENT &&
               std::strcmp(root.name, "Consumer & Notes") == 0,
               "Unexpected accessibility document")) return false;
    sb_ax_node link = {};
    for (size_t i = 1; i < sb_view_ax_count(view); ++i) {
        sb_ax_node node = {};
        if (!check(sb_view_ax_at(view, i, &node) == 0, "Could not read accessibility node"))
            return false;
        if (node.role == SB_AX_LINK) { link = node; break; }
    }
    return check(link.role == SB_AX_LINK && link.w > 0 && link.h > 0 &&
                 link.x > 0 && link.x + link.w == 128 &&
                 sb_view_link_at(view, link.x - 1, link.y + link.h / 2) == 0 &&
                 sb_view_link_at(view, link.x + link.w - 1, link.y + link.h / 2) ==
                     link.handle.node &&
                 std::strcmp(sb_view_link_href(view, link.handle.node), "#next") == 0,
                 "Right-aligned link has unexpected geometry or hit target");
}

static bool exercise_fields(sb_view *view) {
    const char html[] =
        "<form><input name=station value=Ridge-07 readonly>"
        "<input name=observer required minlength=2 maxlength=4><button>Send</button></form>";
    if (!check(sb_view_load_html(view, html, sizeof(html) - 1) == 0 &&
               sb_view_layout(view, 480) == 0, "Could not lay out a form")) return false;
    const size_t station = sb_view_focus_next(view, 0);
    if (!check(station && sb_view_field_readonly(view, station) &&
               sb_view_field_insert(view, "x") == -1, "Expected a read-only station")) return false;
    const size_t observer = sb_view_focus_next(view, 0);
    const size_t send = sb_view_default_button(view, observer);
    if (!check(send && sb_view_required(view, observer) && sb_view_value_missing(view, observer) &&
               sb_view_activate(view, send) == SB_INVALID_FORM &&
               sb_view_focused(view) == observer, "Expected a missing observer")) return false;
    if (!check(sb_view_field_min_length(view, observer) == 2 &&
               sb_view_field_max_length(view, observer) == 4 &&
               sb_view_field_insert(view, "S") == 0 && sb_view_value_too_short(view, observer) &&
               sb_view_activate(view, send) == SB_INVALID_FORM &&
               sb_view_field_insert(view, "ammy") == 0 && sb_view_value_too_long(view, observer) &&
               sb_view_activate(view, send) == SB_INVALID_FORM &&
               sb_view_field_select(view, 0, 5) == 0, "Expected field length errors")) return false;
    sb_form_data data = {};
    char body[64] = {};
    return check(sb_view_field_insert(view, "Sam") == 0 &&
                 sb_view_activate(view, send) == SB_SUBMIT_FORM &&
                 sb_view_encode_form(view, send, &data, body, sizeof(body)) == 0 &&
                 std::strcmp(body, "station=Ridge-07&observer=Sam") == 0, "Unexpected form data");
}

int main() {
    sb_view *view = sb_view_create(measure, nullptr, nullptr);
    if (!exercise(view) || !exercise_fields(view)) {
        sb_view_destroy(view);
        return 1;
    }
    sb_site *site = sb_site_create(view);
    sb_request request = {};
    const char page[] = "<title>Site</title><p>Loaded</p>";
    bool site_ok = check(site && sb_site_open(site, "index.html", 0) == 1 &&
                         sb_site_next(site, &request) == 1 && request.kind == SB_HTML &&
                         sb_site_complete(site, &request, page, sizeof(page) - 1) == 0 &&
                         std::strcmp(sb_view_title(view), "Site") == 0,
                         "Could not load a site through the provider API");
    sb_site_destroy(site);
    sb_view_destroy(view);
    if (!site_ok) return 1;

#ifdef EMBED_UI
    view = sb_srvrui_create(nullptr);
    if (!exercise(view)) {
        sb_view_destroy(view);
        return 1;
    }
    std::vector<uint32_t> pixels(128 * 128);
    desk_canvas canvas = {};
    bool paint_ok = check(desk_canvas_init(&canvas, pixels.data(), 128, 128, 128) == 0 &&
                          sb_srvrui_paint(view, &canvas, {0, 0, 128, 128}, 0) == 0,
                          "Could not paint with the SrvrUI adapter");
    sb_view_destroy(view);
    if (!paint_ok) return 1;
#endif
#ifdef EMBED_CORETEXT
    view = sb_srvrui_create_coretext(nullptr);
    bool coretext_ok = exercise(view);
    sb_view_destroy(view);
    if (!coretext_ok) return 1;
#endif
    std::puts("installed C++ consumer passed");
    return 0;
}
