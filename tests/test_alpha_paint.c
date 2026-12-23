#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <srvr_browser/srvrui.h>

/* With alpha 128, red over #204060 is #902030; blue over that is
 * #481098. These references use the specified nearest-integer blending. */
static const char translucent[] =
    "<style>body{background:#204060}"
    ".outer{height:36px;padding:4px;background:#ff000080;overflow:hidden}"
    ".inner{height:60px;background:rgba(0,0,255,.5)}"
    ".clear{height:18px;background:red;background:transparent}</style>"
    "<div class=outer><div class=inner></div></div><div class=clear></div>";
static const char opaque[] =
    "<style>body{background:#204060}"
    ".outer{height:36px;padding:4px;background:#902030;overflow:hidden}"
    ".inner{height:60px;background:#481098}"
    ".clear{height:18px}</style>"
    "<div class=outer><div class=inner></div></div><div class=clear></div>";

static sb_view *load(const char *html) {
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 48));
    return v;
}

static void compare(sb_view *actual, sb_view *reference, unsigned scale, int scroll, int clipped,
                    int nested) {
    enum { WIDTH = 56, HEIGHT = 50 };
    const int stride = WIDTH * (int)scale + 7;
    const int rows = HEIGHT * (int)scale;
    const size_t count = (size_t)stride * rows;
    uint32_t *a = malloc(count * sizeof *a), *b = malloc(count * sizeof *b);
    assert(a && b);
    for (size_t i = 0; i < count; ++i) a[i] = b[i] = 0xaaaaaaaa;
    struct desk_canvas ca, cb;
    struct desk_rect frame = {3, 2, 48, 40};
    assert(!desk_canvas_init_scaled(&ca, a, WIDTH, HEIGHT, stride, scale));
    assert(!desk_canvas_init_scaled(&cb, b, WIDTH, HEIGHT, stride, scale));
    if (clipped) {
        desk_clip(&ca, (struct desk_rect){5, 6, 25, 20});
        desk_clip(&cb, (struct desk_rect){5, 6, 25, 20});
    }
    struct desk_rect before = ca.clip;
    assert(!sb_srvrui_paint(actual, &ca, frame, scroll));
    assert(!sb_srvrui_paint(reference, &cb, frame, scroll));
    assert(!memcmp(&before, &ca.clip, sizeof before));
    assert(!memcmp(a, b, count * sizeof *a));
    assert(ca.pixel_writes == cb.pixel_writes);
    if (!clipped && nested && scroll == 0) {
        assert(a[(3 * scale) * stride + 4 * scale] == 0x902030);
        assert(a[(7 * scale) * stride + 8 * scale] == 0x481098);
    }
    if (!clipped && nested && scroll == 9)
        assert(a[(38 * scale) * stride + 8 * scale] == 0x204060);
    if (!clipped && !nested && scroll == 0)
        assert(a[(2 * scale) * stride + 3 * scale] == 0xff0000);
    int changed = 0;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < stride; ++x) {
            int lx = x / (int)scale, ly = y / (int)scale;
            int in_frame = lx >= 3 && lx < 51 && ly >= 2 && ly < 42;
            int in_clip = !clipped || (lx >= 5 && lx < 30 && ly >= 6 && ly < 26);
            if (x >= WIDTH * (int)scale || !in_frame || !in_clip)
                assert(a[y * stride + x] == 0xaaaaaaaa);
            else if (a[y * stride + x] != 0xaaaaaaaa)
                ++changed;
        }
    }
    assert(changed > 0);
    free(a);
    free(b);
}

/* A propagated root or body background is painted once over white, including
 * outside the document. Half-transparent red over white is #ff7f7f. */
static void canvas_case(const char *html) {
    sb_view *v = load(html);
    uint32_t pixels[48 * 64];
    struct desk_canvas canvas;
    assert(sb_view_height(v) >= 20);
    assert(!desk_canvas_init(&canvas, pixels, 48, 64, 48));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
    assert(pixels[0] == 0xff7f7f && pixels[10 * 48 + 24] == 0xff7f7f &&
           pixels[63 * 48 + 47] == 0xff7f7f);
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 999));
    assert(pixels[0] == 0xff7f7f && pixels[63 * 48 + 47] == 0xff7f7f);
    sb_view_destroy(v);
}

typedef struct { int x, y; uint32_t color; } sample;

/* Expected colors are independent, precomputed pixel values. Coordinates
 * are document coordinates; verify every physical pixel at each scale. */
static void border_case(const char *html, const sample *points, size_t count,
                        unsigned scale, int scroll) {
    enum { WIDTH = 48, HEIGHT = 40 };
    sb_view *v = load(html);
    int stride = WIDTH * (int)scale, rows = HEIGHT * (int)scale;
    uint32_t *pixels = malloc((size_t)stride * rows * sizeof(*pixels));
    struct desk_canvas canvas;
    assert(pixels && !desk_canvas_init_scaled(&canvas, pixels, WIDTH, HEIGHT, stride, scale));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, scroll));
    for (size_t i = 0; i < count; ++i) {
        int y = points[i].y - scroll;
        if (y < 0 || y >= HEIGHT) continue;
        assert(points[i].x >= 0 && points[i].x < WIDTH);
        for (unsigned dy = 0; dy < scale; ++dy)
            for (unsigned dx = 0; dx < scale; ++dx)
                assert(pixels[(y * (int)scale + (int)dy) * stride +
                              points[i].x * (int)scale + (int)dx] == points[i].color);
    }
    free(pixels);
    sb_view_destroy(v);
}

static void border_pixels(void) {
    /* Half-red over the element's blue background is #80007f. Corners
     * must blend once; border regions are above the element background. */
    const char *alpha = "<style>body{background:#204060}div{width:20px;height:12px;"
                        "background:blue;border:2px solid #ff000080}</style><div></div>";
    const sample edges[] = {{0,0,0x80007f}, {23,0,0x80007f}, {0,15,0x80007f},
                            {23,15,0x80007f}, {10,0,0x80007f}, {10,15,0x80007f},
                            {0,8,0x80007f}, {23,8,0x80007f}, {2,2,0x0000ff},
                            {21,13,0x0000ff}, {24,8,0x204060}, {10,16,0x204060}};
    border_case(alpha, edges, sizeof(edges) / sizeof(edges[0]), 1, 0);
    border_case(alpha, edges, sizeof(edges) / sizeof(edges[0]), 2, 3);

    const char *clear = "<style>body{background:#204060}.a{width:20px;height:12px;"
                        "background:blue;border:2px solid transparent}"
                        ".b{height:4px;background:green}</style><div class=a></div><div class=b></div>";
    const sample transparent[] = {{0,0,0x0000ff}, {23,15,0x0000ff}, {2,2,0x0000ff},
                                  {24,8,0x204060}, {0,15,0x0000ff}, {0,16,0x008000}};
    border_case(clear, transparent, sizeof(transparent) / sizeof(transparent[0]), 2, 0);

    const char *current = "<style>body{background:white}.a,.b{width:8px;height:4px;"
                          "color:green;background:blue}.a{border:2px solid currentColor}"
                          ".b{border:2px solid}</style><div class=a></div><div class=b></div>";
    const sample colors[] = {{0,0,0x008000}, {2,2,0x0000ff}, {11,7,0x008000},
                             {0,8,0x008000}, {2,10,0x0000ff}, {11,15,0x008000}};
    border_case(current, colors, sizeof(colors) / sizeof(colors[0]), 1, 0);

    const char *flex = "<style>body{background:white}.row{display:flex;height:20px}"
                       ".item{width:10px;background:blue;border:2px solid #ff000080}"
                       ".zero{width:10px;height:0;background:blue;border:2px solid #ff000080}"
                       "</style><div class=row><div class=item></div></div><div class=zero></div>";
    const sample geometry[] = {{0,0,0x80007f}, {13,19,0x80007f}, {2,2,0x0000ff},
                               {2,17,0x0000ff}, {14,10,0xffffff},
                               {0,20,0x80007f}, {13,23,0x80007f}, {0,24,0xffffff}};
    border_case(flex, geometry, sizeof(geometry) / sizeof(geometry[0]), 2, 3);
}

/* A body image propagates to the canvas. The decreasing third stop
 * clamps to the preceding 50% stop before interpolation. */
static void gradient_canvas(void) {
    sb_view *v = load("<style>body{background:linear-gradient(to right,red,red 50%,"
                      "blue 10%,blue)}div{height:20px;background:#00000080}</style>"
                      "<div></div>");
    uint32_t pixels[48 * 64];
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, pixels, 48, 64, 48));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 48; ++x) {
            uint32_t expected = x < 24 ? 0xff0000 : 0x0000ff;
            if (y < 20) expected &= 0x7f7f7f;
            assert(pixels[y * 48 + x] == expected);
        }
    sb_view_destroy(v);

    /* Root background wins. Scroll to the last row of a tile and check
     * that the next row starts a fresh tile, even with a partial clip. */
    v = load("<style>html{background:linear-gradient(red,red 50%,blue 50%,blue)}"
             "body{background:green}</style><body></body>");
    struct desk_rect frame = canvas.clip;
    desk_clip(&canvas, (struct desk_rect){2, 0, 40, 3});
    assert(!sb_srvrui_paint(v, &canvas, frame, 63));
    assert(pixels[2] == 0x0000ff && pixels[50] == 0xff0000 && pixels[0] == 0x7f0000);
    sb_view_destroy(v);
}

static void repeating_gradient(void) {
    const char *vertical = "<style>div{width:30px;height:60px;"
        "background:repeating-linear-gradient(to bottom,red 0,red 10px,blue 10px,blue 20px)}"
        "</style><div></div>";
    const sample vertical_points[] = {{0,0,0xff0000}, {0,9,0xff0000}, {0,10,0x0000ff},
        {0,19,0x0000ff}, {0,20,0xff0000}, {0,39,0x0000ff}, {0,40,0xff0000}};
    border_case(vertical, vertical_points, sizeof vertical_points / sizeof vertical_points[0], 1, 0);
    border_case(vertical, vertical_points, sizeof vertical_points / sizeof vertical_points[0], 2, 3);
    const char *horizontal = "<style>div{width:40px;height:10px;"
        "background:repeating-linear-gradient(to right,red 10px,red 20px,blue 20px,blue 30px)}"
        "</style><div></div>";
    const sample horizontal_points[] = {{0,0,0x0000ff}, {9,0,0x0000ff}, {10,0,0xff0000},
        {19,0,0xff0000}, {20,0,0x0000ff}, {29,0,0x0000ff}, {30,0,0xff0000}};
    border_case(horizontal, horizontal_points, sizeof horizontal_points / sizeof horizontal_points[0], 2, 0);
    const char *degenerate = "<style>div{width:20px;height:10px;"
        "background:repeating-linear-gradient(red 5px,white 5px,blue 5px)}</style><div></div>";
    const sample degenerate_points[] = {{0,0,0xbf80bf}, {10,5,0xbf80bf}};
    border_case(degenerate, degenerate_points, sizeof degenerate_points / sizeof degenerate_points[0], 1, 0);
    const char *subpixel = "<style>div{width:40px;height:10px;"
        "background:repeating-linear-gradient(to right,red 0%,blue 1%,white 1%)}"
        "</style><div></div>";
    const sample subpixel_points[] = {{0,0,0x800080}, {10,5,0x800080}};
    border_case(subpixel, subpixel_points, sizeof subpixel_points / sizeof subpixel_points[0], 1, 0);
}

int main(void) {
    sb_view *a = load(translucent), *b = load(opaque);
    compare(a, b, 1, 0, 0, 1);
    compare(a, b, 2, 9, 0, 1);
    compare(a, b, 2, 9, 1, 1);
    sb_view_destroy(a);
    a = load("<style>body{background:#204060}"
             ".outer{height:36px;padding:4px;background:hsl(1turn 100% 50% / 5e-1);overflow:hidden}"
             ".inner{height:60px;background:hwb(-120deg 0% 0% / 50%)}"
             ".clear{height:18px;background:coral;background:hsl(none 0 0 / none)}</style>"
             "<div class=outer><div class=inner></div></div><div class=clear></div>");
    compare(a, b, 1, 0, 0, 1);
    compare(a, b, 2, 9, 1, 1);
    sb_view_destroy(a);
    sb_view_destroy(b);
    a = load("<style>body{background:#204060}div{height:32px;border:2px solid red;"
             "background:#ff000080}span{background:#ff000080}</style>"
             "<div><span>Ink</span></div>");
    b = load("<style>body{background:#204060}div{height:32px;border:2px solid red;"
             "background:#902030}span{background:#c81018}</style>"
             "<div><span>Ink</span></div>");
    compare(a, b, 1, 0, 0, 0);
    compare(a, b, 2, 9, 1, 0);
    sb_view_destroy(a);
    sb_view_destroy(b);
    canvas_case("<style>html{background:#ff000080}div{height:20px}</style>"
                "<body><div></div></body>");
    canvas_case("<style>html{background:transparent}body{background:rgba(255,0,0,.5)}</style>"
                "<body><div style='height:20px'></div></body>");
    gradient_canvas();
    repeating_gradient();
    border_pixels();
    puts("Alpha paint tests passed");
    return 0;
}
