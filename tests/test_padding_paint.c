#include <assert.h>
#include <srvr_browser/accessibility.h>
#include <srvr_browser/srvrui.h>
#include <stdlib.h>
#include <string.h>

static void compare(sb_view *a, sb_view *b, int width, int scale, int scroll) {
    enum { HEIGHT = 120 };
    int stride = width * scale + 5;
    size_t bytes = (size_t)stride * HEIGHT * scale * sizeof(uint32_t);
    uint32_t *left = malloc(bytes), *right = malloc(bytes);
    assert(left && right);
    memset(left, 0xaa, bytes);
    memset(right, 0xaa, bytes);
    struct desk_canvas first, second;
    struct desk_rect area = {0, 0, width, HEIGHT};
    assert(!desk_canvas_init_scaled(&first, left, width, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&second, right, width, HEIGHT, stride, scale));
    assert(!sb_srvrui_paint(a, &first, area, scroll));
    assert(!sb_srvrui_paint(b, &second, area, scroll));
    assert(!memcmp(left, right, bytes));
    int nonblank = 0;
    for (int y = 0; y < HEIGHT * scale; ++y)
        for (int x = 0; x < width * scale; ++x)
            if (left[y * stride + x] != left[0]) nonblank = 1;
    assert(nonblank);
    free(left);
    free(right);
}

static void compare_relative_padding(void) {
    static const char padded[] =
        "<style>html{font-size:20px}.box{font-size:15px}"
        ".inner{background-color:#ffdd99}a{color:#123456}</style>"
        "<div class=box style='padding:1em 10% 1rem 5%'>"
        "<div class=inner><a href='#end'>Island lantern passage across the water</a></div></div>"
        "<div id=end>Destination</div>";
    static const char *references[] = {
        "<style>html{font-size:20px}.box{font-size:15px}"
        ".inner{background-color:#ffdd99}a{color:#123456}</style>"
        "<div class=box><div class=inner style='margin:15px 31px 20px 15px'>"
        "<a href='#end'>Island lantern passage across the water</a></div></div>"
        "<div id=end>Destination</div>",
        "<style>html{font-size:20px}.box{font-size:15px}"
        ".inner{background-color:#ffdd99}a{color:#123456}</style>"
        "<div class=box><div class=inner style='margin:15px 18px 20px 9px'>"
        "<a href='#end'>Island lantern passage across the water</a></div></div>"
        "<div id=end>Destination</div>"
    };
    const int widths[] = {317, 180};
    sb_view *a = sb_srvrui_create(NULL), *b = sb_srvrui_create(NULL);
    assert(a && b && !sb_view_load_html(a, padded, sizeof padded - 1));
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; ++i) {
        /* Percent lengths truncate once against the containing width. */
        assert(!sb_view_load_html(b, references[i], strlen(references[i])));
        assert(!sb_view_layout(a, widths[i]) && !sb_view_layout(b, widths[i]));
        assert(!strcmp(sb_view_text(a), sb_view_text(b)));
        assert(sb_view_fragment_y(a, "#end") > 0);
        assert(sb_view_fragment_y(a, "#end") == sb_view_fragment_y(b, "#end"));
        compare(a, b, widths[i], 1, 0);
        compare(a, b, widths[i], 2, 13);
    }
    sb_view_destroy(a); sb_view_destroy(b);
}

int main(void) {
    compare_relative_padding();
    static const char padded[] =
        "<style>body{line-height:2} .inner{background-color:#fd9}"
        "a{color:#123456}</style>"
        "<div style='padding:10px 20px 30px 40px; padding-right:24px; padding-bottom:14px'>"
        "<div class=inner><a href='#end'>Island lantern passage across the water</a></div></div>"
        "<div id=end>Destination</div>";
    static const char reference[] =
        "<style>body{line-height:2} .inner{background-color:#ffdd99}"
        "a{color:#123456}</style>"
        "<div><div class=inner style='margin:10px 24px 14px 40px'>"
        "<a href='#end'>Island lantern passage across the water</a></div></div>"
        "<div id=end>Destination</div>";
    sb_view *a = sb_srvrui_create(NULL), *b = sb_srvrui_create(NULL);
    assert(a && b);
    assert(!sb_view_load_html(a, padded, sizeof padded - 1));
    assert(!sb_view_load_html(b, reference, sizeof reference - 1));
    const int widths[] = {317, 180};
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; ++i) {
        int width = widths[i];
        assert(!sb_view_layout(a, width) && !sb_view_layout(b, width));
        assert(!strcmp(sb_view_text(a), sb_view_text(b)));
        assert(sb_view_fragment_y(a, "#end") > 0);
        assert(sb_view_fragment_y(a, "#end") == sb_view_fragment_y(b, "#end"));
        compare(a, b, width, 1, 0);
        compare(a, b, width, 2, 13);
        assert(!sb_view_ax_prepare(a));
        int links = 0;
        for (size_t j = 1; j < sb_view_ax_count(a); ++j) {
            sb_ax_node node;
            assert(!sb_view_ax_at(a, j, &node));
            if (node.role == SB_AX_LINK) {
                assert(node.x == 40 && node.y >= 10 && node.w > 0);
                assert(sb_view_link_at(a, node.x, node.y) == node.handle.node);
                ++links;
            }
        }
        assert(links == 1);
    }
    sb_view_destroy(a);
    sb_view_destroy(b);
    return 0;
}
