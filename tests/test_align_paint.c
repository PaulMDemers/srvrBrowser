#include "reading_sweep.h"
#include <srvr_browser/srvrui.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 317, HEIGHT = 120 };

static void compare(sb_view *a, sb_view *b, int scale, int scroll) {
    int stride = WIDTH * scale + 5;
    size_t bytes = (size_t)stride * HEIGHT * scale * sizeof(uint32_t);
    uint32_t *left = malloc(bytes), *right = malloc(bytes);
    assert(left && right);
    memset(left, 0xaa, bytes);
    memset(right, 0xaa, bytes);
    struct desk_canvas first, second;
    struct desk_rect area = {0, 0, WIDTH, HEIGHT};
    assert(!desk_canvas_init_scaled(&first, left, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&second, right, WIDTH, HEIGHT, stride, scale));
    assert(!sb_srvrui_paint(a, &first, area, scroll));
    assert(!sb_srvrui_paint(b, &second, area, scroll));
    assert(!memcmp(left, right, bytes));
    free(left);
    free(right);
}

/* Construct an equivalent left-aligned page with explicit CSS margins.
 * The full canvas includes the link background, selection and checkbox. */
static void reference(void) {
    static const char page[] =
        "<style>body{line-height:2}a{background-color:#f6d790}</style>"
        "<p style='%s'><a href='#end'>Island</a></p>"
        "<p id=end style='%s'><input type=checkbox checked aria-label=Packed></p>";
    sb_view *a = sb_srvrui_create(NULL), *b = sb_srvrui_create(NULL);
    assert(a && b);
    int width = a->measure(a->context, 16, "Island").width;
    int start = (WIDTH - width) / 2;
    char html[512], first[64], last[64];
    snprintf(first, sizeof first, "margin-left:%dpx", start);
    snprintf(last, sizeof last, "margin-left:%dpx", WIDTH - 18);
    int n = snprintf(html, sizeof html, page, "text-align:center", "text-align:end");
    assert(n > 0 && (size_t)n < sizeof html && !sb_view_load_html(a, html, (size_t)n));
    n = snprintf(html, sizeof html, page, first, last);
    assert(n > 0 && (size_t)n < sizeof html && !sb_view_load_html(b, html, (size_t)n));
    assert(!sb_view_layout(a, WIDTH) && !sb_view_layout(b, WIDTH));
    assert(!strcmp(sb_view_text(a), sb_view_text(b)));
    compare(a, b, 1, 0);
    assert(sb_view_find(a, "slan", 0) && sb_view_find(b, "slan", 0));
    compare(a, b, 2, 3);
    assert(!sb_view_ax_prepare(a));
    int links = 0, checks = 0;
    for (size_t i = 1; i < sb_view_ax_count(a); ++i) {
        sb_ax_node node;
        assert(!sb_view_ax_at(a, i, &node));
        if (node.role == SB_AX_LINK) {
            assert(node.x == start && node.w == width && !strcmp(node.name, "Island"));
            assert(!sb_view_link_at(a, start - 1, node.y));
            assert(sb_view_link_at(a, start, node.y) == node.handle.node);
            assert(!sb_view_link_at(a, start + width, node.y));
            ++links;
        } else if (node.role == SB_AX_CHECKBOX) {
            assert(node.x == WIDTH - 18 && node.w == 18);
            assert(sb_view_target_at(a, WIDTH - 1, node.y) == node.handle.node);
            ++checks;
        }
    }
    assert(links == 1 && checks == 1);
    sb_view_destroy(a);
    sb_view_destroy(b);
}

static void paragraph(const char *html, const char *expected) {
    sb_view *a = sb_srvrui_create(NULL), *b = sb_srvrui_create(NULL);
    assert(a && b);
    assert(!sb_view_load_html(a, html, strlen(html)) &&
           !sb_view_load_html(b, expected, strlen(expected)));
    assert(!sb_view_layout(a, WIDTH) && !sb_view_layout(b, WIDTH));
    compare(a, b, 1, 0);
    assert(sb_view_find(a, "222", 0) && sb_view_find(b, "222", 0));
    compare(a, b, 2, 3);
    sb_view_destroy(a);
    sb_view_destroy(b);
}

static void paragraphs(void) {
    /* The first word fits the indented line. The second wraps onto the
     * centered final line. Derive the reference from the atlas metrics. */
    sb_view *v = sb_srvrui_create(NULL);
    assert(v);
    int w = v->measure(v->context, 16, "222").width;
    assert(w > 0 && v->measure(v->context, 16, "111").width == w);
    sb_view_destroy(v);
    char html[256], expected[256];
    int n = snprintf(html, sizeof html,
                     "<p style='width:%dpx;text-indent:20%%;text-align-last:center'>"
                     "<a href='#x'>111 222</a></p>", w * 2);
    assert(n > 0 && (size_t)n < sizeof html);
    n = snprintf(expected, sizeof expected,
                 "<p style='margin-left:%dpx'><a href='#x'>111</a></p>"
                 "<p style='margin-left:%dpx'><a href='#x'>222</a></p>", (2 * w + 2) / 5, w / 2);
    assert(n > 0 && (size_t)n < sizeof expected);
    paragraph(html, expected);
    paragraph("<p style='margin-left:30px;text-indent:-16px'><a href='#x'>222</a></p>",
              "<p style='margin-left:14px'><a href='#x'>222</a></p>");
    paragraph("<p style='text-indent:12px'>111<br>222</p>",
              "<p style='margin-left:12px'>111</p><p>222</p>");
    paragraph("<p style='text-align-last:right'>111<br>222</p>",
              "<p style='text-align:right'>111<br>222</p>");
    paragraph("<div style='text-align-last:left'>"
              "<div align=middle>111</div><center>222</center><h2 align=right>333</h2></div>",
              "<div style='text-align:center'>111</div><div style='text-align:center'>222</div>"
              "<h2 style='text-align:right'>333</h2>");
}

int main(int argc, char **argv) {
    assert(argc == 2 || (argc == 3 && !strcmp(argv[2], "--sweep")));
    reference();
    paragraphs();
    char html[8192], original[8192];
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    size_t n = fread(html, 1, sizeof html, file);
    assert(n && feof(file) && !ferror(file));
    fclose(file);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, n) && !sb_view_layout(v, 800));
    const char *phrase = "Lantern Island and back";
    size_t ticket = 0;
    for (size_t i = 1; i < v->doc.count; ++i)
        if (v->doc.nodes[i].checkbox) ticket = i;
    assert(ticket && !sb_view_focus(v, ticket) && sb_view_activate(v, ticket) == SB_HANDLED);
    assert(sb_view_checked(v, ticket) == 1 && sb_view_find(v, phrase, 0));
    assert(strlen(sb_view_text(v)) < sizeof original);
    strcpy(original, sb_view_text(v));
    assert(!sb_view_layout(v, 320) && sb_view_selection_y(v) >= 0);
    assert(sb_view_checked(v, ticket) == 1 && sb_view_focused(v) == ticket);
    if (argc == 3) sweep_reading_page(v, original, phrase);
    sb_view_destroy(v);
    return 0;
}
