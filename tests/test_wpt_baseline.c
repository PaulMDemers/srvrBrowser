#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Only audited rel=match pairs that render without external resources. See docs/implementation-plan.md
 * for the pin, unsupported features and how to run without baseline checking. */
enum { WIDTH = 800, HEIGHT = 600 };
typedef enum { PASS, FAIL, SKIP } result;
typedef struct pair pair;
static void solid_blocks(const pair *p, const uint32_t *reference, int height);
static void green_square_with_ink(const pair *p, const uint32_t *reference, int height);
static void grid_cyan_magenta(const pair *p, const uint32_t *reference, int height);
static void grid_implicit_pattern(const pair *p, const uint32_t *reference, int height);
static void black_text_without_red(const pair *p, const uint32_t *reference, int height);
static void wrapped_rows(const pair *p, const uint32_t *reference, int height);
static void gradient_ramp(const pair *p, const uint32_t *reference, int height);
static void grid_alignment(const pair *p, const uint32_t *reference, int height);
static void flex_items(const pair *p, const uint32_t *reference, int height);
static void aligned_rows(const pair *p, const uint32_t *reference, int height);
static void decorated_rows(const pair *p, const uint32_t *reference, int height);
static void float_areas(const pair *p, const uint32_t *reference, int height);
static void float_alignment(const pair *p, const uint32_t *reference, int height);
static void order_stripes(const pair *p, const uint32_t *reference, int height);
static void order_columns(const pair *p, const uint32_t *reference, int height);
static void order_text(const pair *p, const uint32_t *reference, int height);
static void selector_text(const pair *p, const uint32_t *reference, int height);
static void visibility_descendant(const pair *p, const uint32_t *reference, int height);
static void abspos_flex_distribution(const pair *p, const uint32_t *reference, int height);
static void colored_text(const pair *p, const uint32_t *reference, int height);
static void hue_bands(const pair *p, const uint32_t *reference, int height);
static void hue_angle_bands(const pair *p, const uint32_t *reference, int height);
static void solid_rectangle(const pair *p, const uint32_t *reference, int height);
static void has_sharing_boxes(const pair *p, const uint32_t *reference, int height);
static void nth_lime_bands(const pair *p, const uint32_t *reference, int height);
struct pair {
    const char *test, *reference;
    result baseline;
    const char *skip;
    void (*validate)(const pair *, const uint32_t *, int);
    uint32_t left, right; /* Guard against a blank or incorrectly painted reference. */
    int width, height;
};
#define GREEN_SQUARE(test) \
    {"css/css-color/" test ".html", "css/css-color/greensquare-ref.html", \
     PASS, NULL, solid_blocks, 0x008000, 0x008000, 192, 192}
#define DECORATION(test, color, min_width, lines) \
    {"css/css-text-decor/text-decoration-" test ".html", \
     "css/css-text-decor/reference/text-decoration-" test "-ref.html", \
     PASS, NULL, decorated_rows, color, 0, min_width, lines}
#define FLEX_JUSTIFY(number) \
    {"css/css-flexbox/justify-content-" number ".htm", \
     "css/css-flexbox/reference/justify-content-001-ref.html", \
     PASS, NULL, solid_blocks, 0x0000ff, 0xffa500, 300, 100}
#define FLEX_GREEN(property, number) \
    {"css/css-flexbox/align-" property "-" number ".htm", "css/css-flexbox/reference/align-content-001-ref.html", \
     PASS, NULL, solid_blocks, 0x008000, 0x008000, 300, 100}
#define FLEX_ITEMS(name) \
    {"css/css-flexbox/flexbox_align-" name ".html", "css/css-flexbox/flexbox_align-" name "-ref.html", \
     PASS, NULL, flex_items, 0, 0, 480, 96}
#define FLEX_LINES(name) \
    {"css/css-flexbox/flexbox_align-content-" name ".html", \
     "css/css-flexbox/flexbox_align-content-" name "-ref.html", PASS, NULL, flex_items, 0, 0, 320, 96}
#define FLEX_SIZING(name) \
    {"css/css-flexbox/" name ".html", "css/reference/ref-filled-green-100px-square.xht", \
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100}
#define NTH_GREEN(name) \
    {"css/selectors/" name ".html", "css/reference/ref-filled-green-100px-square.xht", \
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100}
#define NTH_LAST(name, bands) \
    {"css/selectors/nth-last-child-of-" name ".html", \
     "css/selectors/nth-last-child-of-" name "-ref.html", \
     PASS, NULL, nth_lime_bands, 0, 0, bands, 0}
#define WPT_ZINDEX(number) \
    {"css/CSS2/zindex/z-index-" number ".xht", "css/CSS2/reference/ref-filled-green-100px-square.xht", \
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100}
/* Require the seven nonempty paragraph bands and the twelve single-pixel
 * height probes. Font-dependent line heights may differ across hosts. */
static void calc_width_bands(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    int bands = 0, previous = 0;
    for (int y = 0; y < height; ++y) {
        int right = 0;
        for (int x = 0; x < WIDTH; ++x)
            if (ref[y * WIDTH + x] == 0x008000) right = x + 1;
        if (right && !previous) ++bands;
        if (right) assert(right == (bands == 7 ? 250 : 247));
        previous = right;
    }
    assert(bands == 7);
}
static void calc_height_bars(const pair *p, const uint32_t *ref, int height) {
    const int fixed[] = {50, 50, 75, 45, 40, 30};
    const int minimum[] = {50, 10, 25, 10, 40, 40};
    for (int x = 0; x < 12; ++x) {
        int bottom = x < 6 ? fixed[x] : x == 6 ? 50 : 10;
        if (x >= 6 && strstr(p->test, "min-height")) bottom = minimum[x - 6];
        if (x > 6 && strstr(p->test, "max-height")) bottom = 300;
        for (int y = 0; y < height; ++y)
            assert(ref[y * WIDTH + x] == (y < bottom ? 0x0000ff : 0xffffff));
    }
}
/* The horizontal cases share a reference. For an auto-height ancestor
 * relative percentage offsets disappear, including mixed calculations. */
static void calc_offsets(const pair *p, const uint32_t *ref, int height) {
    const int left[] = {150, 50, 175, 55, 140, 70};
    const int top[] = {50, 50, 75, 45, 40, 30};
    bool horizontal = strstr(p->reference, "-left-") != NULL;
    bool relative = strstr(p->reference, "-relative-") != NULL;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < WIDTH; ++x) {
            bool blue = false;
            if (horizontal && y < 18)
                blue = x >= left[y / 3] && x < left[y / 3] + 100;
            if (!horizontal && x < 36) {
                int start = relative && x >= 21 ? 0 : top[(x / 3) % 6];
                blue = y >= start && y < start + 10;
            }
            assert(ref[y * WIDTH + x] == (blue ? 0x0000ff : 0xffffff));
        }
    }
}
/* Count distinct yellow paragraphs inside the green borders. Font metrics
 * may change the line height, but the horizontal offsets are fixed. */
static void calc_spacing(const pair *p, const uint32_t *ref, int height) {
    int width = strstr(p->test, "padding") ? 500 : 506;
    int bands = 0, previous = 0;
    for (int y = 0; y < height; ++y) {
        const uint32_t *row = ref + y * WIDTH;
        int yellow = 0;
        for (int x = 0; x < width; ++x) yellow |= row[x] == 0xffff00;
        if (yellow && !previous) ++bands;
        if (yellow) {
            int left = bands == 5 ? 25 : bands == 4 ? 15 : 0;
            int right = bands == 5 ? 25 : bands == 2 ? 15 : 0;
            assert(row[0] == 0x008000 && row[width - 1] == 0x008000);
            assert(row[width - 4 - right] == 0xffff00);
            if (left) assert(row[2 + left] == 0xffffff);
            if (right) assert(row[width - 3 - right] == 0xffffff);
        }
        previous = yellow;
    }
    assert(bands == 5);
}
/* Check the leading ink in all seven lines without assuming a line height. */
static void calc_indent(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    int lines = 0, left = WIDTH;
    for (int y = 0; y <= height; ++y) {
        int x = 0;
        if (y == height) x = WIDTH;
        else while (x < WIDTH && ref[y * WIDTH + x] == 0xffffff) ++x;
        if (x == WIDTH && left < WIDTH) {
            int start = lines == 6 ? 250 : 247;
            assert(left >= start && left <= start + 2);
            ++lines;
            left = WIDTH;
        } else if (x < left) left = x;
    }
    assert(lines == 7);
}
/* Sample beyond each final stop and bracket the 90px hard edge. */
static void calc_gradient(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    assert(height > 105);
    const uint32_t last[] = {0x0000ff, 0x00ff00, 0x00ff00, 0xffff00, 0x008000};
    for (int i = 0; i < 5; ++i) {
        int x = 55 + 105 * i;
        assert(ref[104 * WIDTH + x] == last[i]);
        assert(ref[105 * WIDTH + x] == 0xffffff);
    }
    assert(ref[94 * WIDTH + 55] == 0x00ff00 && ref[95 * WIDTH + 55] == 0x0000ff);
}
static void two_position_stops(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    assert(height > 100);
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 100; ++x)
            assert(ref[y * WIDTH + x] == (y >= 25 && y < 75 ? 0x0000ff : 0xff0000));
}
static void horizontal_stops(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    assert(height > 100);
    for (int y = 0; y <= 100; ++y)
        for (int x = 0; x <= 100; ++x)
            assert(ref[y * WIDTH + x] == (y == 100 || x == 100 ? 0xffffff :
                                           x < 50 ? 0x0000ff : 0x008000));
}
/* Two black bars under a line of text. Find the bottom of the second
 * bar to avoid depending on font metrics for the text. */
static void border_width_bars(const pair *p, const uint32_t *ref, int height) {
    int bottom = height;
    while (bottom && ref[(bottom - 1) * WIDTH] == 0xffffff) --bottom;
    int top = bottom - 2 * p->height - 5;
    assert(top > 0);
    for (int y = top - 1; y < height; ++y) {
        int bar = (y >= top && y < top + p->height) ||
                  (y >= bottom - p->height && y < bottom);
        for (int x = 0; x < WIDTH; ++x)
            assert(ref[y * WIDTH + x] == (bar && x < p->width ? 0 : 0xffffff));
    }
}
#define BLUE_BORDER(name, width) \
    {"css/CSS2/borders/border-" name ".xht", "css/CSS2/borders/border-" name "-ref.xht", \
     PASS, NULL, solid_blocks, 0x0000ff, 0x0000ff, width, 96}
#define BORDER_WIDTH(number, width) \
    {"css/CSS2/borders/border-left-width-" number ".xht", \
     "css/CSS2/borders/border-left-width-" number "-ref.xht", \
     PASS, NULL, border_width_bars, 0, 0, width, 96}
/* The 50% stop of a corner gradient goes through both adjacent
 * vertices. No pixel center lies on that line in these 2:1 boxes. */
static void corner_gradients(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    assert(height > 400);
    for (int box = 0; box < 4; ++box) {
        for (int y = 0; y < 100; ++y) for (int x = 0; x < 200; ++x) {
            int u = box == 1 || box == 2 ? 199 - x : x;
            int v = box >= 2 ? 99 - y : y;
            assert(ref[(box * 100 + y) * WIDTH + x] == (u + 2 * v < 199 ? 0 : 0xd3d3d3));
        }
    }
}
/* Two red ellipses of radii 60px and 40px on aquamarine. Work in
 * doubled pixel-center coordinates, independently of the gradient code. */
static void tiled_ellipses(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    assert(height >= 200);
    for (int y = 0; y < 200; ++y) for (int x = 0; x < 600; ++x) {
        int u = 2 * (x % 300 - 230) + 1;
        int v = 2 * (y - 100) + 1;
        assert(ref[y * WIDTH + x] == (4*u*u + 9*v*v < 57600 ? 0xff0000 : 0x7fffd4));
    }
}
/* Check every pixel between the transparent top/bottom borders, including
 * both black walls, the white gutters and the centered orange-to-blue ramp. */
static void auto_gradient_height(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    assert(height >= 480);
    for (int y = 0; y < 400; ++y) {
        unsigned t = 2*y + 1;
        uint32_t ramp = ((255*(800-t)+400)/800 << 16) | ((165*(800-t)+400)/800 << 8) |
                        (255*t+400)/800;
        for (int x = 0; x < 480; ++x) {
            uint32_t expected = x < 40 || x >= 440 ? 0 : x >= 140 && x < 340 ? ramp : 0xffffff;
            assert(ref[(y+40)*WIDTH+x] == expected);
        }
    }
}
/* Conic references use four axis-aligned regions. Check them without
 * deriving a single angle from the engine's own gradient implementation. */
static void quadrants(const pair *p, const uint32_t *ref, int height) {
    const uint32_t rotated[] = {0x0000ff,0,0x008000,0xff0000};
    const uint32_t shifted[] = {0,0xff0000,0x0000ff,0x008000};
    const uint32_t repeated[] = {0xffffff,0,0,0xffffff};
    const uint32_t doubled[] = {0x008000,0xff0000,0x0000ff,0x0000ff};
    const uint32_t *colors = rotated;
    int edge = p->width/2;
    if (strstr(p->test,"center")) { colors = shifted; edge = 50; }
    else if (strstr(p->test,"repeating")) colors = repeated;
    else if (strstr(p->test,"multiple-position")) colors = doubled;
    assert(height >= p->height);
    for (int y = 0; y < p->height; ++y) for (int x = 0; x < p->width; ++x)
        assert(ref[y*WIDTH+x] == colors[(x >= edge) + 2*(y >= edge)]);
}
static void conic_math(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    assert(height >= 430);
    for (int y = 0; y < 430; ++y) for (int x = 0; x < 100; ++x) {
        int row = y % 110;
        uint32_t expected = row >= 100 ? 0xffffff : row < 50 && x >= 50 ? 0x00ff00 : 0x0000ff;
        assert(ref[y*WIDTH+x] == expected);
    }
}
/* The reference arranges 25 empty inline blocks. Each contributes
 * four 20px squares to one continuous 10 by 10 checkerboard. */
static void conic_tiles(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    assert(height >= 200);
    for (int y = 0; y < 200; ++y) for (int x = 0; x < 200; ++x)
        assert(ref[y*WIDTH+x] == (((x/20+y/20)&1) ? 0 : 0xffffff));
}
/* Two solid green boxes, then a blue box with a green upper-right
 * quarter. The collapsed space between siblings depends on the font. */
static void conic_hint(const pair *p, const uint32_t *ref, int height) {
    (void)p;
    int spacing = 0;
    while (spacing < 16 && ref[100 + spacing] == 0xffffff) ++spacing;
    assert(height > 100 && spacing > 0 && spacing < 16);
    for (int y = 0; y <= 100; ++y) for (int x = 0; x < WIDTH; ++x) {
        int col = x / (100 + spacing), local = x % (100 + spacing);
        uint32_t expected = 0xffffff;
        if (y < 100 && col < 3 && local < 100)
            expected = col < 2 || (local >= 50 && y < 50) ? 0x00ff00 : 0x0000ff;
        assert(ref[y*WIDTH+x] == expected);
    }
}
/* The independent reference uses four adjacent inline blocks. Verify
 * box edges, the surrounding blue space and ink in every label. */
static void percentage_cards(const pair *p, const uint32_t *ref, int height) {
    const uint32_t colors[] = {0xffff00,0xffc0cb,0xadd8e6,0x808080};
    assert(height >= 146);
    int w = p->width;
    for (int i = 0; i < 4; ++i) {
        int ink = 0;
        for (int x = 1+i*w; x < 1+(i+1)*w; ++x) {
            for (int y = 17; y < 145; ++y) {
                uint32_t color = ref[y*WIDTH+x];
                if (y < 33 || y >= 129) assert(color == 0x0000ff);
                else if (y >= 64) assert(color == colors[i]);
                else if (color != colors[i]) ++ink;
            }
        }
        assert(ink > 0 && ink < w*24);
    }
    assert(ref[100*WIDTH+1+4*w] == (w == 48 ? 0 : 0x0000ff));
}
#define RATIO_GREEN(kind, number) \
    {"css/css-sizing/aspect-ratio/" kind "-aspect-ratio-" number ".html", \
     "css/reference/ref-filled-green-100px-square.xht", PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100}
/* The reference uses positioned boxes. Both content bands and the
 * entire padded 100px area must survive independently of grid sizing. */
static void padded_columns(const pair *p, const uint32_t *reference, int height) {
    assert(height >= p->height);
    for (int y = 0; y < p->height; ++y) {
        for (int x = 0; x < p->width; ++x) {
            bool content = y < 20 && ((x >= 8 && x < 28) || (x >= 48 && x < 88));
            assert(reference[y * WIDTH + x] == (content ? p->left : p->right));
        }
        assert(reference[y * WIDTH + p->width] == 0xffffff);
    }
}

#define SUPPORTS(name) \
    {"css/css-conditional/at-supports-" name ".html", "css/css-conditional/at-supports-001-ref.html", \
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100}

#define CASCADE_GREEN(name) \
    {"css/css-cascade/" name ".html", \
     "css/css-cascade/reference/ref-filled-green-100px-square.xht", PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100}

static const pair cases[] = {
    {"css/css-cascade/all-prop-revert-color.html", "css/css-cascade/reference/ref-green-text.html",
     PASS, NULL, colored_text, 0x008000, 0, 0, 0},
    CASCADE_GREEN("revert-layer-001"),
    CASCADE_GREEN("revert-layer-002"),
    CASCADE_GREEN("revert-layer-003"),
    CASCADE_GREEN("revert-layer-005"),
    CASCADE_GREEN("revert-layer-006"),
    CASCADE_GREEN("revert-layer-007"),
    CASCADE_GREEN("revert-layer-009"),
    CASCADE_GREEN("revert-layer-012"),
    CASCADE_GREEN("revert-val-001"),
    CASCADE_GREEN("revert-val-002"),
    SUPPORTS("001"), SUPPORTS("002"), SUPPORTS("003"), SUPPORTS("007"),
    SUPPORTS("010"), SUPPORTS("016"), SUPPORTS("038"), SUPPORTS("039"),
    SUPPORTS("selector-001"), SUPPORTS("selector-003"), SUPPORTS("selector-004"),
    {"css/css-conditional/at-supports-selector-detecting-invalid-in-logical-combinations.html",
     "css/css-conditional/at-supports-selector-detecting-invalid-in-logical-combinations-ref.html",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 800},
    {"css/css-grid/layout-algorithm/grid-max-content-tracks-items-with-paddings-001.html",
     "css/css-grid/layout-algorithm/grid-max-content-tracks-items-with-paddings-001-ref.html",
     PASS, NULL, padded_columns, 0x800080, 0x0000ff, 100, 100},
    RATIO_GREEN("flex", "001"),
    RATIO_GREEN("flex", "002"),
    RATIO_GREEN("flex", "005"),
    RATIO_GREEN("flex", "009"),
    RATIO_GREEN("flex", "013"),
    RATIO_GREEN("flex", "014"),
    RATIO_GREEN("flex", "019"),
    RATIO_GREEN("flex", "021"),
    RATIO_GREEN("flex", "022"),
    RATIO_GREEN("flex", "038"),
    RATIO_GREEN("flex", "039"),
    RATIO_GREEN("flex", "043"),
    RATIO_GREEN("flex", "044"),
    RATIO_GREEN("grid", "015"),
    RATIO_GREEN("grid", "018"),
    RATIO_GREEN("grid", "024"),
    RATIO_GREEN("grid", "025"),
    RATIO_GREEN("grid", "027"),
    RATIO_GREEN("grid", "032"),
    RATIO_GREEN("grid", "033"),
    RATIO_GREEN("grid", "036"),
    RATIO_GREEN("grid", "037"),
    RATIO_GREEN("grid", "041"),
    RATIO_GREEN("grid", "042"),
    RATIO_GREEN("block", "001"),
    RATIO_GREEN("block", "002"),
    RATIO_GREEN("block", "004"),
    RATIO_GREEN("block", "005"),
    RATIO_GREEN("block", "006"),
    RATIO_GREEN("block", "007"),
    RATIO_GREEN("block", "008"),
    RATIO_GREEN("block", "010"),
    RATIO_GREEN("block", "013"),
    RATIO_GREEN("block", "015"),
    RATIO_GREEN("block", "016"),
    RATIO_GREEN("block", "019"),
    RATIO_GREEN("block", "020"),
    RATIO_GREEN("block", "021"),
    RATIO_GREEN("block", "025"),
    RATIO_GREEN("block", "026"),
    RATIO_GREEN("block", "027"),
    RATIO_GREEN("block", "030"),
    RATIO_GREEN("block", "032"),
    RATIO_GREEN("block", "033"),
    RATIO_GREEN("block", "036"),
    RATIO_GREEN("block", "040"),
    RATIO_GREEN("block", "044"),
    RATIO_GREEN("block", "047"),
    RATIO_GREEN("block", "049"),
    RATIO_GREEN("block", "058"),
    {"css/css-flexbox/flexbox_flex-0-0-Npercent.html",
     "css/css-flexbox/flexbox_flex-0-0-Npercent-ref.html",
     PASS, NULL, percentage_cards, 0, 0, 128, 96},
    {"css/css-flexbox/flexbox_flex-0-1-Npercent.html",
     "css/css-flexbox/flexbox_flex-0-1-Npercent-ref.html",
     PASS, NULL, percentage_cards, 0, 0, 128, 96},
    {"css/css-flexbox/flexbox_flex-0-1-Npercent-shrink.html",
     "css/css-flexbox/flexbox_flex-0-1-Npercent-shrink-ref.html",
     PASS, NULL, percentage_cards, 0, 0, 48, 96},
    {"css/css-images/conic-gradient-calc-angle-percentage.html",
     "css/css-images/conic-gradient-calc-angle-percentage-ref.html",
     PASS, NULL, conic_hint, 0, 0, 0, 0},
    {"css/css-images/tiled-conic-gradients.html", "css/css-images/tiled-conic-gradients-ref.html",
     PASS, NULL, conic_tiles, 0, 0, 0, 0},
    {"css/css-images/conic-gradient-math-function-percentage.html",
     "css/css-images/conic-gradient-math-function-percentage-ref.html",
     PASS, NULL, conic_math, 0, 0, 0, 0},
    {"css/css-images/conic-gradient-angle.html",
     "css/css-images/reference/200x200-blue-black-green-red.html",
     PASS, NULL, quadrants, 0, 0, 200, 200},
    {"css/css-images/conic-gradient-angle-negative.html",
     "css/css-images/reference/200x200-blue-black-green-red.html",
     PASS, NULL, quadrants, 0, 0, 200, 200},
    {"css/css-images/out-of-range-color-stop-conic.html",
     "css/css-images/reference/200x200-blue-black-green-red.html",
     PASS, NULL, quadrants, 0, 0, 200, 200},
    {"css/css-images/conic-gradient-center.html",
     "css/css-images/conic-gradient-center-ref.html",
     PASS, NULL, quadrants, 0, 0, 200, 200},
    {"css/css-images/multiple-position-color-stop-conic.html",
     "css/css-images/reference/100x100-blue-green.html",
     PASS, NULL, horizontal_stops, 0, 0, 0, 0},
    {"css/css-images/multiple-position-color-stop-conic-2.html",
     "css/css-images/multiple-position-color-stop-conic-2-ref.html",
     PASS, NULL, quadrants, 0, 0, 100, 100},
    {"css/css-images/normalization-conic.html",
     "css/css-images/reference/100x100-blue.html",
     PASS, NULL, solid_blocks, 0x0000ff, 0x0000ff, 100, 100},
    {"css/css-images/normalization-conic-2.html",
     "css/css-images/reference/100x100-blue.html",
     PASS, NULL, solid_blocks, 0x0000ff, 0x0000ff, 100, 100},
    {"css/css-images/normalization-conic-degenerate.html",
     "css/css-images/reference/100x100-blue.html",
     PASS, NULL, solid_blocks, 0x0000ff, 0x0000ff, 100, 100},
    {"css/css-images/repeating-conic-gradient.html",
     "css/css-images/repeating-conic-gradient-ref.html",
     PASS, NULL, quadrants, 0, 0, 200, 200},
    {"css/css-backgrounds/background-size-041.html", "css/css-backgrounds/reference/background-size-041-ref.html",
     PASS, NULL, auto_gradient_height, 0, 0, 0, 0},
    {"css/css-backgrounds/background-size-042.html", "css/css-backgrounds/reference/background-size-041-ref.html",
     PASS, NULL, auto_gradient_height, 0, 0, 0, 0},
    {"css/css-images/tiled-radial-gradients.html",
     "css/css-images/tiled-radial-gradients-ref.html",
     PASS, NULL, tiled_ellipses, 0, 0, 0, 0},
    {"css/css-images/linear-gradient-non-square.html",
     "css/css-images/reference/linear-gradient-non-square-ref.html",
     PASS, NULL, corner_gradients, 0, 0, 0, 0},
    BLUE_BORDER("left-003", 5),
    BLUE_BORDER("right-003", 5),
    BLUE_BORDER("top-005", 96),
    BLUE_BORDER("right-005", 96),
    BLUE_BORDER("bottom-005", 96),
    BLUE_BORDER("left-005", 96),
    BORDER_WIDTH("003", 1),
    BORDER_WIDTH("006", 96),
    BORDER_WIDTH("025", 16),
    BORDER_WIDTH("061", 480),
    {"css/css-images/multiple-position-color-stop-linear.html",
     "css/css-images/reference/100x100-blue-green.html",
     PASS, NULL, horizontal_stops, 0, 0, 0, 0},
    {"css/css-images/multiple-position-color-stop-linear-2.html",
     "css/css-images/multiple-position-color-stop-linear-2-ref.html",
     PASS, NULL, two_position_stops, 0, 0, 0, 0},
    {"css/css-values/calc-background-linear-gradient-1.html", "css/css-values/calc-background-linear-gradient-1-ref.html",
     PASS, NULL, calc_gradient, 0, 0, 0, 0},
    {"css/css-values/calc-text-indent-1.html", "css/css-values/calc-text-indent-1-ref.html",
     PASS, NULL, calc_indent, 0, 0, 0, 0},
    {"css/css-values/calc-margin-block-1.html", "css/css-values/calc-margin-block-1-ref.html",
     PASS, NULL, calc_spacing, 0, 0, 0, 0},
    {"css/css-values/calc-padding-block-1.html", "css/css-values/calc-padding-block-1-ref.html",
     PASS, NULL, calc_spacing, 0, 0, 0, 0},
    {"css/css-values/calc-offsets-relative-left-1.html", "css/css-values/calc-offsets-relative-left-1-ref.html",
     PASS, NULL, calc_offsets, 0, 0, 0, 0},
    {"css/css-values/calc-offsets-relative-right-1.html", "css/css-values/calc-offsets-relative-left-1-ref.html",
     PASS, NULL, calc_offsets, 0, 0, 0, 0},
    {"css/css-values/calc-offsets-relative-top-1.html", "css/css-values/calc-offsets-relative-top-1-ref.html",
     PASS, NULL, calc_offsets, 0, 0, 0, 0},
    {"css/css-values/calc-offsets-relative-bottom-1.html", "css/css-values/calc-offsets-relative-top-1-ref.html",
     PASS, NULL, calc_offsets, 0, 0, 0, 0},
    {"css/css-values/calc-offsets-absolute-left-1.html", "css/css-values/calc-offsets-relative-left-1-ref.html",
     PASS, NULL, calc_offsets, 0, 0, 0, 0},
    {"css/css-values/calc-offsets-absolute-right-1.html", "css/css-values/calc-offsets-relative-left-1-ref.html",
     PASS, NULL, calc_offsets, 0, 0, 0, 0},
    {"css/css-values/calc-offsets-absolute-top-1.html", "css/css-values/calc-offsets-absolute-top-1-ref.html",
     PASS, NULL, calc_offsets, 0, 0, 0, 0},
    {"css/css-values/calc-offsets-absolute-bottom-1.html", "css/css-values/calc-offsets-absolute-top-1-ref.html",
     PASS, NULL, calc_offsets, 0, 0, 0, 0},
    {"css/css-values/calc-max-height-block-1.html", "css/css-values/calc-max-height-block-1-ref.html",
     PASS, NULL, calc_height_bars, 0, 0, 0, 0},
    {"css/css-values/calc-width-block-1.html", "css/css-values/calc-width-block-1-ref.html",
     PASS, NULL, calc_width_bands, 0, 0, 0, 0},
    {"css/css-values/calc-min-width-block-1.html", "css/css-values/calc-width-block-1-ref.html",
     PASS, NULL, calc_width_bands, 0, 0, 0, 0},
    {"css/css-values/calc-max-width-block-1.html", "css/css-values/calc-width-block-1-ref.html",
     PASS, NULL, calc_width_bands, 0, 0, 0, 0},
    {"css/css-values/calc-height-block-1.html", "css/css-values/calc-height-block-1-ref.html",
     PASS, NULL, calc_height_bars, 0, 0, 0, 0},
    {"css/css-values/calc-min-height-block-1.html", "css/css-values/calc-min-height-block-1-ref.html",
     PASS, NULL, calc_height_bars, 0, 0, 0, 0},
    {"css/css-grid/implicit-grids/grid-support-grid-auto-columns-rows-002.html",
     "css/css-grid/reference/grid-support-grid-auto-columns-rows-002-ref.html",
     PASS, NULL, grid_implicit_pattern, 0, 0, 0, 0},
    {"css/css-grid/grid-items/grid-items-contribution-negative-margins.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/css-grid/grid-items/grid-item-percentage-size-in-positioned-grid-001.html",
     "css/css-grid/grid-items/grid-item-percentage-size-in-positioned-grid-001-ref.html",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/css-grid/grid-items/grid-minimum-size-grid-items-010.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/css-grid/grid-items/grid-minimum-size-grid-items-019.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/css-grid/grid-definition/grid-item-grid-container-percentage-rows-001.html",
     "css/css-grid/grid-definition/grid-item-grid-container-percentage-rows-001-ref.html",
     PASS, NULL, grid_cyan_magenta, 0, 0, 0, 0},
    {"css/css-grid/grid-items/grid-item-containing-block-003.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/css-grid/grid-items/grid-item-containing-block-004.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/CSS2/positioning/abspos-width-004.xht", "css/CSS2/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/CSS2/normal-flow/height-090.xht", "css/CSS2/normal-flow/height-001-ref.xht",
     PASS, NULL, black_text_without_red, 0, 0, 0, 0},
    {"css/CSS2/normal-flow/height-092.xht", "css/CSS2/normal-flow/height-001-ref.xht",
     PASS, NULL, black_text_without_red, 0, 0, 0, 0},
    {"css/CSS2/normal-flow/height-093.xht", "css/CSS2/normal-flow/height-001-ref.xht",
     PASS, NULL, black_text_without_red, 0, 0, 0, 0},
    {"css/CSS2/normal-flow/max-height-090.xht", "css/CSS2/normal-flow/height-001-ref.xht",
     PASS, NULL, black_text_without_red, 0, 0, 0, 0},
    {"css/CSS2/positioning/left-offset-percentage-002.xht",
     "css/CSS2/positioning/left-offset-percentage-002-ref.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/CSS2/positioning/top-offset-percentage-002.xht",
     "css/CSS2/positioning/left-offset-percentage-002-ref.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    WPT_ZINDEX("001"), WPT_ZINDEX("002"), WPT_ZINDEX("003"),
    WPT_ZINDEX("004"), WPT_ZINDEX("005"), WPT_ZINDEX("006"),
    WPT_ZINDEX("007"), WPT_ZINDEX("008"), WPT_ZINDEX("009"),
    WPT_ZINDEX("010"), WPT_ZINDEX("011"), WPT_ZINDEX("012"),
    WPT_ZINDEX("013"), WPT_ZINDEX("014"),
    {"css/CSS2/positioning/absolute-non-replaced-width-027.xht",
     "css/CSS2/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/css-flexbox/flexbox_order-abspos-space-around.html",
     "css/css-flexbox/flexbox_order-abspos-space-around-ref.html",
     PASS, NULL, abspos_flex_distribution, 0, 0, 0, 0},
    {"css/css-values/q-unit-case-insensitivity-001.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/css-values/q-unit-case-insensitivity-002.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    {"css/CSS2/visufx/visibility-descendants-002.html",
     "css/CSS2/visufx/visibility-descendants-002-ref.html",
     PASS, NULL, visibility_descendant, 0, 0, 0, 0},
    {"css/mediaqueries/mq-range-001.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100},
    NTH_GREEN("nth-child-of-attribute"),
    NTH_GREEN("nth-child-of-classname-002"),
    NTH_GREEN("nth-child-of-has"),
    NTH_GREEN("nth-child-of-not"),
    NTH_GREEN("nth-child-of-nth-child"),
    NTH_LAST("classname", 2),
    NTH_LAST("style-sharing-1", 3),
    NTH_LAST("style-sharing-2", 3),
    {"css/selectors/has-style-sharing-007.html", "css/selectors/has-style-sharing-007-ref.html",
     PASS, NULL, has_sharing_boxes, 0, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-54.xml", "css/selectors/old-tests/reference/three-paragraph-lime-characters.xht",
     PASS, NULL, colored_text, 0x00ff00, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-55.xml", "css/selectors/old-tests/reference/three-paragraph-lime-characters.xht",
     PASS, NULL, colored_text, 0x00ff00, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-56.xml", "css/selectors/old-tests/reference/three-paragraph-lime-characters.xht",
     PASS, NULL, colored_text, 0x00ff00, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-59.xml", "css/selectors/old-tests/reference/three-paragraph-lime-characters.xht",
     PASS, NULL, colored_text, 0x00ff00, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-60.xml", "css/selectors/old-tests/reference/three-paragraph-lime-characters.xht",
     PASS, NULL, colored_text, 0x00ff00, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-83.xml", "css/selectors/old-tests/css3-modsel-83-ref.xml",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-184d.xml", "css/selectors/old-tests/css3-modsel-184-ref.xht",
     PASS, NULL, colored_text, 0x00ff00, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-184e.xml", "css/selectors/old-tests/css3-modsel-184-ref.xht",
     PASS, NULL, colored_text, 0x00ff00, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-184f.xml", "css/selectors/old-tests/css3-modsel-184-ref.xht",
     PASS, NULL, colored_text, 0x00ff00, 0, 0, 0},
    {"css/CSS2/selectors/attribute-selector-002.xht", "css/CSS2/reference/filler-text-below-green.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/attribute-value-selector-001.xht", "css/CSS2/selectors/attribute-value-selector-001-ref.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/attribute-value-selector-002.xht", "css/CSS2/selectors/attribute-value-selector-001-ref.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/attribute-value-selector-003.xht", "css/CSS2/selectors/attribute-value-selector-001-ref.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/attribute-value-selector-005.html", "css/CSS2/reference/filler-text-below-green.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/attribute-value-selector-006.xht", "css/CSS2/reference/filler-text-below-green.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-87.xml", "css/selectors/old-tests/reference/bq-u-u-u-green.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/selectors/old-tests/css3-modsel-90.xml", "css/selectors/old-tests/reference/bq-u-u-u-green.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/combinator-002.xht", "css/CSS2/reference/filler-text-below-green.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/combinator-003.xht", "css/CSS2/reference/filler-text-below-green.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/sibling-selector-001.xht", "css/CSS2/selectors/sibling-selector-001-ref.xht",
     PASS, NULL, selector_text, 0, 0, 1, 0},
    {"css/CSS2/selectors/sibling-selector-002.xht", "css/CSS2/reference/filler-text-below-green.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    {"css/CSS2/selectors/sibling-selector-003.xht", "css/CSS2/selectors/sibling-selector-003-ref.xht",
     PASS, NULL, selector_text, 0, 0, 0, 0},
    FLEX_SIZING("flex-basis-001"),
    FLEX_SIZING("flex-basis-002"),
    FLEX_SIZING("flex-basis-005"),
    FLEX_SIZING("flex-basis-006"),
    FLEX_SIZING("flex-basis-007"),
    FLEX_SIZING("flex-basis-008"),
    FLEX_SIZING("flex-basis-010"),
    FLEX_SIZING("flex-basis-012"),
    FLEX_SIZING("flex-grow-002"),
    FLEX_SIZING("flex-grow-006"),
    FLEX_SIZING("flex-grow-007"),
    FLEX_SIZING("flex-shrink-001"),
    FLEX_SIZING("flex-shrink-003"),
    FLEX_SIZING("flex-shrink-004"),
    FLEX_SIZING("flex-shrink-005"),
    FLEX_SIZING("flex-shrink-008"),
    {"css/css-flexbox/flex-order.html", "css/css-flexbox/flex-order-ref.html",
     PASS, NULL, order_stripes, 0x00ff00, 0xff0000, 100, 100},
    {"css/css-flexbox/flexible-order.html", "css/css-flexbox/reference/flexible-order-ref.html",
     PASS, NULL, order_stripes, 0x0000ff, 0, 200, 22},
    {"css/css-flexbox/flexbox_order.html", "css/css-flexbox/flexbox_order-ref.html",
     PASS, NULL, order_columns, 0, 0, 128, 24},
    {"css/css-flexbox/flexbox-order-only-flexitems.html",
     "css/css-flexbox/reference/flexbox-order-only-flexitems-ref.html",
     PASS, NULL, order_text, 0, 0, 0, 0},
    {"css/css-flexbox/flexbox_flow-column-reverse-wrap-reverse.html",
     "css/css-flexbox/flexbox_flow-column-reverse-wrap-reverse-ref.html",
     PASS, NULL, float_areas, 28672, 0, 0, 0},
    {"css/css-flexbox/flexbox_flow-column-reverse-wrap.html",
     "css/css-flexbox/flexbox_flow-column-reverse-wrap-ref.html",
     PASS, NULL, float_areas, 28672, 0, 0, 0},
    {"css/css-flexbox/flexbox_flow-column-wrap-reverse.html",
     "css/css-flexbox/flexbox_flow-column-wrap-reverse-ref.html",
     PASS, NULL, float_areas, 29696, 0, 0, 0},
    {"css/css-flexbox/flexbox_flow-column-wrap.html",
     "css/css-flexbox/flexbox_flow-column-wrap-ref.html",
     PASS, NULL, float_areas, 29696, 0, 0, 0},
    {"css/css-flexbox/flex-align-content-center.html",
     "css/css-flexbox/reference/flex-align-content-center-ref.html",
     PASS, NULL, float_alignment, 0, 0, 128, 96},
    {"css/css-flexbox/flex-align-content-end.html",
     "css/css-flexbox/reference/flex-align-content-end-ref.html",
     PASS, NULL, float_alignment, 0, 0, 128, 224},
    {"css/css-flexbox/flex-align-content-space-around.html",
     "css/css-flexbox/reference/flex-align-content-space-around-ref.html",
     PASS, NULL, float_alignment, 0, 0, 128, 224},
    {"css/css-flexbox/flex-align-content-space-between.html",
     "css/css-flexbox/reference/flex-align-content-space-between-ref.html",
     PASS, NULL, float_alignment, 0, 0, 128, 224},
    {"css/css-flexbox/flex-align-content-start.html",
     "css/css-flexbox/reference/flex-align-content-start-ref.html",
     PASS, NULL, float_alignment, 0, 0, 128, 224},
    {"css/CSS2/floats/float-avoids-float-with-margin-001.html",
     "css/CSS2/floats/float-avoids-float-with-margin-ref.html",
     PASS, NULL, float_areas, 500, 400, 0, 0},
    {"css/CSS2/floats/float-avoids-float-with-margin-002.html",
     "css/CSS2/floats/float-avoids-float-with-margin-002-ref.html",
     PASS, NULL, float_areas, 800, 400, 0, 0},
    {"css/CSS2/floats/float-avoids-float-with-margin-003.html",
     "css/CSS2/floats/float-avoids-float-with-margin-003-ref.html",
     PASS, NULL, float_areas, 600, 400, 0, 0},
    {"css/CSS2/floats/float-avoids-float-with-margin-004.html",
     "css/CSS2/floats/float-avoids-float-with-margin-004-ref.html",
     PASS, NULL, float_areas, 500, 400, 0, 0},
    {"css/CSS2/floats/float-avoids-float-with-margin-005.html",
     "css/CSS2/floats/float-avoids-float-with-margin-004-ref.html",
     PASS, NULL, float_areas, 500, 400, 0, 0},
    {"css/CSS2/floats/float-avoids-float-with-margin-006.html",
     "css/CSS2/floats/float-avoids-float-with-margin-006-ref.html",
     PASS, NULL, float_areas, 800, 400, 0, 0},
    {"css/CSS2/floats/float-avoids-float-with-margin-007.html",
     "css/CSS2/floats/float-avoids-float-with-margin-007-ref.html",
     PASS, NULL, float_areas, 500, 500, 0, 0},
    {"css/CSS2/floats/float-avoids-float-with-margin-008.html",
     "css/CSS2/floats/float-avoids-float-with-margin-008-ref.html",
     PASS, NULL, float_areas, 1000, 500, 0, 0},
    {"css/CSS2/floats/float-avoids-float-with-margin-012.html",
     "css/CSS2/floats/float-avoids-float-with-margin-012-ref.html",
     PASS, NULL, float_areas, 800, 600, 0, 0},
    {"css/CSS2/floats/float-no-content-beside-001.html",
     "css/CSS2/floats/float-no-content-beside-001-ref.html",
     PASS, NULL, float_areas, 2988, 0, 0, 0},
    /* CSS Color 4 uses two 12em by 6em blocks against a 12em square.
     * Check the actual colored area as well as equality: ignoring em
     * dimensions on both pages must not produce a passing blank result. */
    /* Inheritance carries the keyword through the middle element. The
     * innermost green text and its background must be indistinguishable. */
    GREEN_SQUARE("currentcolor-001"),
    GREEN_SQUARE("currentcolor-002"),
    GREEN_SQUARE("hex-001"),
    GREEN_SQUARE("hex-002"),
    GREEN_SQUARE("hsl-001"),
    GREEN_SQUARE("hsl-002"),
    GREEN_SQUARE("hsl-003"),
    GREEN_SQUARE("hsl-004"),
    GREEN_SQUARE("hsl-005"),
    GREEN_SQUARE("hsl-006"),
    GREEN_SQUARE("hsl-007"),
    GREEN_SQUARE("hsl-008"),
    GREEN_SQUARE("hsla-001"),
    GREEN_SQUARE("hsla-002"),
    GREEN_SQUARE("hsla-003"),
    GREEN_SQUARE("hsla-004"),
    GREEN_SQUARE("hsla-005"),
    GREEN_SQUARE("hsla-006"),
    GREEN_SQUARE("hsla-007"),
    GREEN_SQUARE("hsla-008"),
    GREEN_SQUARE("hwb-001"),
    {"css/css-color/hwb-003.html", "css/css-color/hwb-003-ref.html",
     PASS, NULL, solid_blocks, 0x808080, 0x808080, 192, 192},
    {"css/css-color/hwb-004.html", "css/css-color/hwb-004-ref.html",
     PASS, NULL, solid_blocks, 0x33b333, 0x33b333, 192, 192},
    {"css/css-color/hwb-005.html", "css/css-color/hwb-005-ref.html",
     PASS, NULL, solid_rectangle, 0x898989, 0x898989, 192, 192},
    {"css/css-color/named-001.html", "css/css-color/rebeccapurple-ref.html",
     PASS, NULL, solid_blocks, 0x663399, 0x663399, 160, 160},
    {"css/css-color/background-color-hsl-001.html", "css/css-color/background-color-hsl-001-ref.html",
     PASS, NULL, hue_bands, 0, 0, 0, 0},
    {"css/css-color/background-color-hsl-002.html", "css/css-color/background-color-hsl-002-ref.html",
     PASS, NULL, hue_bands, 0, 0, 0, 0},
    {"css/css-color/background-color-hsl-003.html", "css/css-color/background-color-hsl-003-ref.html",
     PASS, NULL, hue_angle_bands, 0, 0, 0, 0},
    {"css/css-color/background-color-hsl-004.html", "css/css-color/background-color-hsl-004-ref.html",
     PASS, NULL, hue_bands, 0, 0, 0, 0},
    {"css/css-color/hex-003.html", "css/css-color/hex-003-ref.html",
     PASS, NULL, solid_blocks, 0x007700, 0x007700, 192, 192},
    {"css/css-color/hex-004.html", "css/css-color/hex-003-ref.html",
     PASS, NULL, solid_blocks, 0x007700, 0x007700, 192, 192},
    GREEN_SQUARE("rgb-001"),
    GREEN_SQUARE("rgb-002"),
    GREEN_SQUARE("rgb-003"),
    GREEN_SQUARE("rgb-004"),
    GREEN_SQUARE("rgb-005"),
    GREEN_SQUARE("rgb-006"),
    GREEN_SQUARE("rgb-007"),
    GREEN_SQUARE("rgb-008"),
    GREEN_SQUARE("rgba-001"),
    GREEN_SQUARE("rgba-002"),
    GREEN_SQUARE("rgba-003"),
    GREEN_SQUARE("rgba-004"),
    GREEN_SQUARE("rgba-005"),
    GREEN_SQUARE("rgba-006"),
    GREEN_SQUARE("rgba-007"),
    GREEN_SQUARE("rgba-008"),
    {"css/selectors/selector-structural-pseudo-root.html",
     "css/selectors/selector-structural-pseudo-root-ref.html",
     PASS, NULL, solid_blocks, 0x008000, 0x008000, WIDTH, HEIGHT},
    {"css/css-flexbox/display-flex-001.htm", "css/css-flexbox/reference/align-content-001-ref.html",
     PASS, NULL, solid_blocks, 0x008000, 0x008000, 300, 100},
    {"css/css-flexbox/flex-001.htm", "css/css-flexbox/reference/justify-content-001-ref.html",
     PASS, NULL, solid_blocks, 0x0000ff, 0xffa500, 300, 100},
    {"css/css-images/linear-gradient-1.html", "css/css-images/linear-gradient-ref.html",
     PASS, NULL, gradient_ramp, 0, 0, 400, 300},
    {"css/css-images/linear-gradient-2.html", "css/css-images/linear-gradient-ref.html",
     PASS, NULL, gradient_ramp, 0, 0, 400, 300},
    FLEX_GREEN("content", "001"),
    FLEX_GREEN("content", "002"),
    FLEX_GREEN("content", "003"),
    FLEX_GREEN("content", "004"),
    FLEX_GREEN("content", "005"),
    FLEX_GREEN("content", "006"),
    {"css/css-flexbox/align-content-007.htm", "css/reference/ref-filled-green-200px-square.html",
     PASS, NULL, solid_blocks, 0x008000, 0x008000, 200, 200},
    FLEX_LINES("center"),
    FLEX_LINES("flexstart"),
    FLEX_LINES("flexend"),
    FLEX_LINES("spacebetween"),
    FLEX_LINES("spacearound"),
    FLEX_LINES("stretch"),
    FLEX_LINES("stretch-2"),
    FLEX_GREEN("items", "001"),
    FLEX_GREEN("items", "002"),
    FLEX_GREEN("items", "003"),
    FLEX_GREEN("items", "005"),
    FLEX_ITEMS("items-center"),
    FLEX_ITEMS("items-center-2"),
    FLEX_ITEMS("items-flexstart"),
    FLEX_ITEMS("items-flexstart-2"),
    FLEX_ITEMS("items-flexend"),
    FLEX_ITEMS("items-flexend-2"),
    FLEX_ITEMS("items-stretch"),
    FLEX_ITEMS("self-center"),
    FLEX_ITEMS("self-auto"),
    FLEX_ITEMS("self-flexend"),
    FLEX_ITEMS("self-flexstart"),
    FLEX_ITEMS("self-stretch"),
    FLEX_JUSTIFY("001"),
    FLEX_JUSTIFY("002"),
    FLEX_JUSTIFY("003"),
    FLEX_JUSTIFY("004"),
    FLEX_JUSTIFY("005"),
    {"css/css-grid/alignment/grid-align-content-space-between-001.html",
     "css/css-grid/alignment/grid-align-content-space-between-001-ref.html",
     PASS, NULL, grid_alignment, 0x008000, 0xffffff, 50, 25},
    {"css/css-grid/alignment/grid-align-content-end-001.html",
     "css/css-grid/alignment/grid-align-content-end-001-ref.html",
     PASS, NULL, solid_blocks, 0x008000, 0x008000, 50, 50},
    {"css/css-grid/alignment/grid-justify-content-end-001.html",
     "css/css-grid/alignment/grid-justify-content-end-001-ref.html",
     PASS, NULL, grid_alignment, 0x008000, 0xffffff, 50, 50},
    {"css/css-grid/alignment/grid-justify-content-space-between-001.html",
     "css/css-grid/alignment/grid-justify-content-space-between-001-ref.html",
     PASS, NULL, grid_alignment, 0x008000, 0xffffff, 25, 50},
    {"css/css-grid/grid-definition/grid-repeat-integer-001.html",
     "css/reference/ref-filled-green-100px-square-only.html", PASS, NULL, solid_blocks, 0x008000, 0x008000, 100, 100},
    {"css/css-grid/grid-definition/grid-repeat-integer-002.html",
     "css/reference/ref-filled-green-100px-square-only.html", PASS, NULL, solid_blocks, 0x008000, 0x008000, 100, 100},
    {"css/css-grid/grid-definition/grid-repeat-integer-003.html",
     "css/reference/ref-filled-green-100px-square-only.html", PASS, NULL, solid_blocks, 0x008000, 0x008000, 100, 100},
    {"css/css-text/white-space/white-space-wrap-after-nowrap-001.html",
     "css/css-text/white-space/reference/white-space-wrap-after-nowrap-001-ref.html",
     PASS, NULL, wrapped_rows, 0x0000ff, 0x000000, 104, 36},
    DECORATION("line", 0x000000, 100, 12),
    DECORATION("shorthands-001", 0x008000, 40, 1),
    DECORATION("subelements-004", 0x0000ff, 700, 2),
    DECORATION("subelements-005", 0x000000, 200, 2),
    {"css/css-text/text-align/text-align-last-wins-001.html",
     "css/css-text/text-align/reference/text-align-last-wins-001-ref.html",
     PASS, NULL, aligned_rows, 0x000000, 0xffffff, 300, 2},
    {"css/mediaqueries/mq-invalid-media-type-001.html", "css/reference/ref-filled-green-100px-square.xht",
     PASS, NULL, green_square_with_ink, 0x008000, 0x008000, 100, 100}
};
#undef WPT_ZINDEX
#undef FLEX_SIZING
#undef FLEX_LINES
#undef FLEX_ITEMS
#undef FLEX_GREEN
#undef FLEX_JUSTIFY
#undef GREEN_SQUARE
#undef DECORATION

static sb_view *load(const char *root, const char *path, int skip) {
    char filename[4096], bytes[65536];
    int n = snprintf(filename, sizeof(filename), "%s/%s", root, path);
    assert(n > 0 && (size_t)n < sizeof(filename));
    FILE *fp = fopen(filename, "rb");
    assert(fp);
    size_t length = fread(bytes, 1, sizeof(bytes), fp);
    assert(length && !ferror(fp) && feof(fp));
    fclose(fp);
    if (skip) return NULL;
    sb_view *v = sb_srvrui_create(NULL);
    size_t path_length = strlen(path);
    int xhtml = (path_length >= 4 && !strcmp(path + path_length - 4, ".xht")) ||
                (path_length >= 6 && !strcmp(path + path_length - 6, ".xhtml")) ||
                (path_length >= 4 && !strcmp(path + path_length - 4, ".xml"));
    assert(v && !(xhtml ? sb_view_load_xhtml(v, bytes, length) :
                           sb_view_load_html(v, bytes, length)) && !sb_view_layout(v, WIDTH));
    return v;
}

static void render(sb_view *v, uint32_t *pixels, int height, int scale) {
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, WIDTH, height, WIDTH * scale, scale));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
}

static void solid_blocks(const pair *p, const uint32_t *reference, int height) {
    int start = -1, colored = 0;
    for (int i = 0; i < WIDTH * height; ++i) {
        assert(reference[i] != 0xff0000);
        if (reference[i] == p->left || reference[i] == p->right) {
            if (start < 0) start = i;
            int x = i % WIDTH - start % WIDTH, y = i / WIDTH - start / WIDTH;
            assert(x >= 0 && x < p->width && y >= 0 && y < p->height);
            assert(reference[i] == (x < p->width / 2 ? p->left : p->right));
            ++colored;
        }
    }
    assert(colored == p->width * p->height);
}

/* Locate the complete rectangle without treating antialiased text pixels
 * of the same gray as part of its bounding box. */
static void solid_rectangle(const pair *p, const uint32_t *reference, int height) {
    int left = -1, top = -1;
    for (int y = 0; y < height; ++y) {
        int run = 0;
        for (int x = 0; x < WIDTH; ++x) {
            uint32_t pixel = reference[y * WIDTH + x];
            assert(pixel != 0xff0000);
            run = pixel == p->left ? run + 1 : 0;
            if (left < 0 && run == p->width) { left = x + 1 - run; top = y; }
        }
    }
    assert(left >= 0 && top >= 0 && left + p->width <= WIDTH && top + p->height <= height);
    for (int y = top; y < top + p->height; ++y)
        for (int x = left; x < left + p->width; ++x)
            assert(reference[y * WIDTH + x] == p->left);
}

static void green_square_with_ink(const pair *p, const uint32_t *reference, int height) {
    int ink = 0;
    solid_blocks(p, reference, height);
    for (int i = 0; i < WIDTH * height; ++i)
        if (reference[i] == 0x000000) ++ink;
    assert(ink > 0);
}

static void grid_cyan_magenta(const pair *p, const uint32_t *reference, int height) {
    (void)p;
    int left = -1, top = -1, cyan = 0, magenta = 0, ink = 0;
    for (int i = 0; i < WIDTH * height; ++i) {
        uint32_t pixel = reference[i];
        assert(pixel != 0xff0000);
        if (pixel == 0x00ffff) {
            if (left < 0) { left = i % WIDTH; top = i / WIDTH; }
            ++cyan;
        } else if (pixel == 0xff00ff) ++magenta;
        else if (pixel == 0) ++ink;
    }
    assert(left >= 5 && top >= 5 && left + 205 <= WIDTH && top + 205 <= height);
    assert(cyan == 20000 && magenta == 20000 && ink > 4100);
    for (int y = -5; y < 205; ++y)
        for (int x = -5; x < 205; ++x) {
            uint32_t expected = x < 0 || x >= 200 || y < 0 || y >= 200 ? 0 :
                                y < 100 ? 0x00ffff : 0xff00ff;
            assert(reference[(top + y) * WIDTH + left + x] == expected);
        }
}

static void grid_implicit_pattern(const pair *p, const uint32_t *reference, int height) {
    (void)p;
    int left = -1, top = -1, counts[6] = {0}, caption_ink = 0;
    const uint32_t colors[] = {0x800080, 0xffa500, 0x008000, 0xffc0cb, 0xc0c0c0, 0x0000ff};
    const int expected[] = {1000, 2000, 750, 1500, 3000, 2750};
    for (int i = 0; i < WIDTH * height; ++i)
        if (reference[i] == colors[0]) { left = i % WIDTH; top = i / WIDTH; break; }
    assert(left >= 0 && top > 0 && left + 100 <= WIDTH && top + 110 <= height);
    for (int i = top * WIDTH; i < WIDTH * height; ++i)
        for (int c = 0; c < 6; ++c)
            if (reference[i] == colors[c]) ++counts[c];
    for (int c = 0; c < 6; ++c) assert(counts[c] == expected[c]);
    for (int i = 0; i < top * WIDTH; ++i) if (reference[i] == 0) ++caption_ink;
    assert(caption_ink > 0);
    for (int y = 0; y < 110; ++y)
        for (int x = 0; x < 100; ++x) {
            uint32_t color = x >= 75 ? colors[5] : y >= 70 ? colors[4] :
                             y >= 40 ? (x < 25 ? colors[2] : colors[3]) :
                                       (x < 25 ? colors[0] : colors[1]);
            assert(reference[(top + y) * WIDTH + left + x] == color);
        }
}

static void black_text_without_red(const pair *p, const uint32_t *reference, int height) {
    int ink = 0, top = height, bottom = -1;
    (void)p;
    for (int i = 0; i < WIDTH * height; ++i) {
        assert(reference[i] != 0xff0000);
        if (reference[i] == 0x000000) {
            int y = i / WIDTH;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
            ++ink;
        }
    }
    assert(ink > 20 && bottom - top >= 12);
}

/* The references position three 8em boxes in two or three columns.
 * Check both blue gutters, the right edge of every box and label ink.
 * In two columns the third item shares the first item's horizontal slot. */
static void flex_items(const pair *p, const uint32_t *reference, int height) {
    const uint32_t colors[] = {0xffff00, 0xffc0cb, 0xadd8e6};
    const int top = 17, left = 1, columns = p->width / 160;
    int rows[3] = {0}, ink[3] = {0};
    assert(height >= top + p->height);
    for (int col = 0; col < columns; ++col) {
        for (int y = top; y < top + p->height; ++y) {
            const uint32_t *row = reference + y * WIDTH + left + col * 160;
            for (int x = 0; x < 16; ++x)
                assert(row[x] == 0x0000ff && row[144 + x] == 0x0000ff);
            if (row[143] == 0x0000ff) continue;
            int i = col;
            if (columns == 2 && !col && row[143] == colors[2]) i = 2;
            assert(row[143] == colors[i]);
            ++rows[i];
            for (int x = 16; x < 144; ++x)
                if (row[x] != colors[i]) ++ink[i];
        }
    }
    for (int i = 0; i < 3; ++i) assert(rows[i] >= 16 && ink[i] > 0);
}

/* Independently check the black-to-red and red-to-gold ramps at pixel
 * centers. All three pages use gradients, including the reference. */
static void gradient_ramp(const pair *p, const uint32_t *reference, int height) {
    assert(height >= p->height);
    for (int y = 0; y < p->height; ++y) {
        for (int x = 0; x < p->width; ++x) {
            int t = 2 * (x % 200) + 1;
            uint32_t expected = x < 200 ? (uint32_t)((255 * t + 200) / 400) << 16
                : 0xff0000 | (uint32_t)((215 * t + 200) / 400) << 8;
            assert(reference[y * WIDTH + x] == expected);
        }
    }
}

/* The space-between reference uses flex to check a grid. Verify its
 * exact gap independently so a shared distribution bug cannot pass. */
static void grid_alignment(const pair *p, const uint32_t *reference, int height) {
    int first_y = -1, count = 0;
    /* The column flex reference has two 50 by 25px bands separated
     * by a 50px gap. Check both positions independently of the grid. */
    if (p->height == 25) {
        for (int i = 0; i < WIDTH * height; ++i) {
            if (reference[i] != p->left) continue;
            if (first_y < 0) first_y = i / WIDTH;
            int y = i / WIDTH - first_y;
            assert(i % WIDTH < p->width && (y < 25 || (y >= 75 && y < 100)));
            ++count;
        }
        assert(count == 2 * p->width * p->height);
        return;
    }
    int inset = p->width == 50 ? 10 : 0;
    for (int i = 0; i < WIDTH * height; ++i) {
        if (reference[i] != p->left) continue;
        if (first_y < 0) first_y = i / WIDTH;
        assert(i / WIDTH - first_y < p->height);
        ++count;
    }
    assert(first_y >= 0 && first_y <= height - p->height && count == 50 * p->height);
    for (int y = first_y; y < first_y + p->height; ++y) {
        for (int x = 0; x < 100; ++x) {
            int green = x >= 100 - p->width || (!inset && x < p->width);
            assert(reference[y * WIDTH + x + inset] == (green ? p->left : p->right));
        }
    }
}

/* Six 10ch digit boxes and two 1em ideograph boxes. Verify the two-pixel
 * border and ink on both lines in every row, independently of equality. */
static void wrapped_rows(const pair *p, const uint32_t *reference, int height) {
    assert(height >= 8 * p->height);
    for (int row = 0; row < 8; ++row) {
        int width = row < 6 ? p->width : 20;
        int ink[2] = {0};
        for (int y = 0; y < p->height; ++y) {
            for (int x = 0; x < width; ++x) {
                uint32_t pixel = reference[(row * p->height + y) * WIDTH + x];
                if (x < 2 || x >= width - 2 || y < 2 || y >= p->height - 2)
                    assert(pixel == p->left);
                else if (pixel == p->right)
                    ++ink[y >= p->height / 2];
            }
        }
        assert(ink[0] && ink[1]);
    }
}

/* Find the solid top and bottom borders below the instructions. On each
 * line the word "right" must have ink only near the right edge of the box. */
static void aligned_rows(const pair *p, const uint32_t *reference, int height) {
    const int border = 3;
    int first = -1, end = -1;
    for (int y = 0; y < height; ++y) {
        int x = 0;
        while (x < p->width + 2 * border && reference[y * WIDTH + x] == p->left) ++x;
        if (x != p->width + 2 * border) continue;
        if (first < 0) first = y + border;
        else if (y >= first) { end = y; break; }
    }
    assert(first > 0 && end > first && (end - first) % p->height == 0);
    int line = (end - first) / p->height;
    for (int row = 0; row < p->height; ++row) {
        int ink = 0;
        for (int y = first + row * line; y < first + (row + 1) * line; ++y) {
            const uint32_t *pixels = reference + y * WIDTH + border;
            assert(pixels[-1] == p->left && pixels[p->width] == p->left);
            for (int x = 0; x < p->width; ++x) {
                if (x < p->width - 64) assert(pixels[x] == p->right);
                if (x >= p->width - 8 && pixels[x] != p->right) ++ink;
            }
        }
        assert(ink);
    }
}

/* Require long continuous strokes in the reference. Equality by itself
 * cannot detect an engine ignoring both shorthand and longhand declarations. */
static void decorated_rows(const pair *p, const uint32_t *reference, int height) {
    int lines = 0;
    for (int y = 0; y < height; ++y) {
        int length = 0;
        for (int x = 0; x < WIDTH; ++x) {
            if (reference[y * WIDTH + x] == p->left) ++length;
            else length = 0;
            if (length >= p->width) { ++lines; break; }
        }
    }
    if (lines != p->height)
        fprintf(stderr, "%s expected %d decoration lines, found %d\n", p->test, p->height, lines);
    assert(lines == p->height);
}

/* Exact blue and green areas for boxes, gutters and borders. */
static void float_areas(const pair *p, const uint32_t *reference, int height) {
    unsigned blue = 0, green = 0, ink = 0;
    for (int i = 0; i < WIDTH * height; ++i) {
        blue += reference[i] == 0x0000ff;
        green += reference[i] == 0x008000;
        ink += reference[i] == 0;
    }
    assert(blue == p->left && green == p->right);
    if (!green) assert(ink > 0);
}

/* Four 8em by 2em green labels cut out of a 20em red background.
 * Allow the white glyph coverage to vary with the font atlas. */
static void float_alignment(const pair *p, const uint32_t *reference, int height) {
    int red = 0, green = 0;
    for (int i = 0; i < WIDTH * height; ++i) {
        red += reference[i] == 0xff0000;
        green += reference[i] == 0x008000;
    }
    int area = 4 * p->width * 32;
    assert(red == 320 * p->height - area && green > area * 3 / 4 && green < area);
}

/* Three 100px squares, or three centered 200px labels on one line.
 * The latter have ink around the center of each colored strip. */
static void order_stripes(const pair *p, const uint32_t *reference, int height) {
    int labels = p->width == 200;
    int start = labels ? (WIDTH - 3 * p->width) / 2 : 0;
    uint32_t colors[] = {p->left, labels ? 0xff0000 : 0xffa500, p->right};
    assert(height > p->height);
    for (int i = 0; i < 3; ++i) {
        int left = start + i * p->width, ink = 0;
        for (int y = 0; y < p->height; ++y) {
            for (int x = 0; x < p->width; ++x) {
                if (reference[y * WIDTH + left + x] != colors[i]) {
                    assert(labels && abs(x - p->width / 2) < 20);
                    ++ink;
                }
            }
        }
        assert(!labels || ink > 0);
        assert(reference[p->height * WIDTH + left] == 0xffffff);
    }
}

static void order_columns(const pair *p, const uint32_t *reference, int height) {
    uint32_t colors[] = {0xffc0cb, 0, 0xffff00, 0xff00ff};
    assert(height > 145);
    for (int i = 0; i < 4; ++i) {
        int x = 17 + 160 * (i % 2), y = 49 + 56 * (i / 2);
        int ink = 0;
        for (int row = y; row < y + p->height; ++row) {
            assert(reference[row * WIDTH + x - 1] == 0x0000ff);
            assert(reference[row * WIDTH + x + p->width] == 0x0000ff);
            for (int col = x; col < x + p->width; ++col)
                ink += reference[row * WIDTH + col] != colors[i];
        }
        assert(ink > 0 && ink < p->width * p->height / 4);
    }
}

/* The non-flex control has a long instruction and a short second line. */
static void order_text(const pair *p, const uint32_t *reference, int height) {
    (void)p;
    assert(height > 44);
    int ink[2] = {0};
    for (int y = 0; y < 44; ++y)
        for (int x = 0; x < WIDTH; ++x)
            ink[y / 22] += reference[y * WIDTH + x] != 0xffffff;
    assert(ink[1] > 100 && ink[0] > 2 * ink[1]);
}

/* Verify the two purple and one blue 1em squares, including their order,
 * complete interiors and white edges. Their absolute vertical origin is not
 * fixed by this guard. */
static void has_sharing_boxes(const pair *p, const uint32_t *reference, int height) {
    const uint32_t colors[] = {0x800080, 0x800080, 0x0000ff};
    int cursor = 0, purple = 0, blue = 0;
    (void)p;
    for (int i = 0; i < WIDTH * height; ++i) {
        purple += reference[i] == colors[0];
        blue += reference[i] == colors[2];
    }
    assert(purple == 2 * 16 * 16 && blue == 16 * 16);
    for (size_t box = 0; box < sizeof colors / sizeof colors[0]; ++box) {
        int top = -1, left = -1;
        for (int y = cursor; y < height && top < 0; ++y)
            for (int x = 0; x < WIDTH; ++x)
                if (reference[y * WIDTH + x] == colors[0] ||
                    reference[y * WIDTH + x] == colors[2]) {
                    top = y;
                    left = x;
                    break;
                }
        assert(top >= 0 && left >= 0 && top + 16 <= height && left + 16 <= WIDTH);
        assert(reference[top * WIDTH + left] == colors[box]);
        for (int y = top; y < top + 16; ++y) {
            for (int x = left; x < left + 16; ++x)
                assert(reference[y * WIDTH + x] == colors[box]);
            if (left > 0) assert(reference[y * WIDTH + left - 1] == 0xffffff);
            if (left + 16 < WIDTH) assert(reference[y * WIDTH + left + 16] == 0xffffff);
        }
        for (int x = left; x < left + 16; ++x) {
            if (top > 0) assert(reference[(top - 1) * WIDTH + x] == 0xffffff);
            if (top + 16 < height) assert(reference[(top + 16) * WIDTH + x] == 0xffffff);
        }
        cursor = top + 16;
    }
}

/* The reverse-index references contain separate lime paragraph bands and
 * black text. Count full rows rather than allowing a common blank rendering. */
static void nth_lime_bands(const pair *p, const uint32_t *reference, int height) {
    int bands = 0, in_band = 0, black = 0;
    for (int y = 0; y < height; ++y) {
        int lime = 0;
        for (int x = 0; x < WIDTH; ++x) {
            uint32_t pixel = reference[y * WIDTH + x];
            lime += pixel == 0x00ff00;
            black += pixel == 0;
        }
        int row = lime > 100;
        if (row && !in_band) ++bands;
        in_band = row;
    }
    assert(bands == p->width && black > 5);
}

/* The reference must contain green test text and black instructions. For
 * the immediate-sibling boundary, require black ink below the green line. */
static void selector_text(const pair *p, const uint32_t *reference, int height) {
    int green = 0, black = 0, last_green = -1, black_below = 0;
    for (int i = 0; i < WIDTH * height; ++i) {
        if (reference[i] == 0x008000) { ++green; last_green = i / WIDTH; }
        if (reference[i] == 0x000000) ++black;
    }
    assert(green > 5 && black > 5);
    if (p->width) {
        for (int i = (last_green + 1) * WIDTH; i < WIDTH * height; ++i)
            black_below += reference[i] == 0x000000;
        assert(black_below > 5);
    }
}

/* The hidden line occupies space inside a blue border. Its visible child
 * must leave green ink below that line; glyph coverage varies by atlas. */
static void visibility_descendant(const pair *p, const uint32_t *reference, int height) {
    int blue = 0, green = 0, black = 0;
    int left = WIDTH, right = -1, top = height, bottom = -1;
    int green_left = WIDTH, green_right = -1, green_top = height, green_bottom = -1;
    (void)p;
    for (int y = 0; y < height; ++y) for (int x = 0; x < WIDTH; ++x) {
        uint32_t pixel = reference[y * WIDTH + x];
        assert(pixel != 0xff0000);
        if (pixel == 0x0000ff) {
            ++blue;
            if (x < left) left = x;
            if (x > right) right = x;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        } else if (pixel == 0x008000) {
            ++green;
            if (x < green_left) green_left = x;
            if (x > green_right) green_right = x;
            if (y < green_top) green_top = y;
            if (y > green_bottom) green_bottom = y;
        } else if (pixel == 0x000000) ++black;
    }
    assert(blue > 1000 && green > 5 && black > 5);
    assert(right - left > 700 && bottom > top);
    assert(green_left > left && green_right < right &&
           green_top >= top + 10 && green_bottom < bottom);
}

/* Three 5em yellow items in a 27em blue box; the empty positioned child
 * must not consume flex space. Sample well below text and require its ink. */
static void abspos_flex_distribution(const pair *p, const uint32_t *reference, int height) {
    const int left[] = {33, 177, 321};
    int ink[3] = {0};
    (void)p;
    assert(height > 129 && WIDTH > 434);
    for (int x = 0; x < 434; ++x) {
        uint32_t expected = x == 0 || x == 433 ? 0x000000 : 0x0000ff;
        for (int i = 0; i < 3; ++i)
            if (x >= left[i] && x < left[i] + 80) expected = 0xffff00;
        assert(reference[100 * WIDTH + x] == expected);
    }
    for (int i = 0; i < 3; ++i)
        for (int y = 1; y < 40; ++y)
            for (int x = left[i]; x < left[i] + 80; ++x)
                ink[i] += reference[y * WIDTH + x] == 0x000000;
    assert(ink[0] > 0 && ink[1] > 0 && ink[2] > 0);
    assert(reference[100 * WIDTH + 434] == 0xffffff);
}

static void colored_text(const pair *p, const uint32_t *reference, int height) {
    int ink = 0;
    for (int i = 0; i < WIDTH * height; ++i) {
        assert(reference[i] != 0xff0000);
        ink += reference[i] == p->left;
    }
    assert(ink > 50);
}

/* These references also use HSL. Require several green shades, including
 * translucent rows, so dropping HSL on both sides cannot yield a blank pass. */
static void hue_bands(const pair *p, const uint32_t *reference, int height) {
    int green = 0, shades = 0;
    unsigned char seen[256] = {0};
    (void)p;
    for (int i = 0; i < WIDTH * height; ++i) {
        uint32_t c = reference[i];
        unsigned r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        if (g > r + 10 && g > b + 10) { ++green; seen[r] = 1; }
    }
    for (int i = 0; i < 256; ++i) shades += seen[i];
    assert(green > 1000 && shades >= 3);
}

static void hue_angle_bands(const pair *p, const uint32_t *reference, int height) {
    int green = 0, blue = 0;
    (void)p;
    for (int i = 0; i < WIDTH * height; ++i) {
        uint32_t c = reference[i];
        unsigned r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        green += g > r + 10 && g > b + 10;
        blue += b > r + 10 && b > g + 10;
    }
    assert(green > 1000 && blue > 1000);
}

static result compare(const char *root, const pair *p) {
    sb_view *test = load(root, p->test, p->skip != NULL);
    sb_view *ref = load(root, p->reference, p->skip != NULL);
    if (p->skip) {
        printf("SKIP %s (%s)\n", p->test, p->skip);
        return SKIP;
    }
    /* Include the end of tall test pages, including late cascade cases. */
    int height = HEIGHT;
    if (sb_view_height(test) > height) height = sb_view_height(test);
    if (sb_view_height(ref) > height) height = sb_view_height(ref);
    assert(height <= 4096);
    int differences = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        size_t count = (size_t)WIDTH * height * scale * scale;
        uint32_t *actual = malloc(count * sizeof(*actual));
        uint32_t *reference = malloc(count * sizeof(*reference));
        assert(actual && reference);
        render(test, actual, height, scale);
        render(ref, reference, height, scale);
        /* Detailed geometry guards use logical pixels. At double density
         * also reject two matching empty frames independently. */
        if (scale == 1) p->validate(p, reference, height);
        else {
            size_t i = 1;
            while (i < count && reference[i] == reference[0]) ++i;
            if (i == count) {
                /* The :root test intentionally fills the entire viewport. */
                assert(p->validate == solid_blocks && p->width == WIDTH && p->height == height);
                assert(p->left == p->right && reference[0] == p->left);
            }
        }
        int mismatches = 0;
        for (size_t i = 0; i < count; ++i)
            if (actual[i] != reference[i]) ++mismatches;
        if (mismatches) fprintf(stderr, "%s at %dx: %d different pixels\n", p->test, scale, mismatches);
        differences += mismatches;
        free(reference);
        free(actual);
    }
    sb_view_destroy(test);
    sb_view_destroy(ref);
    printf("%s %s (%d different pixels across 1x and 2x)\n", differences ? "FAIL" : "PASS", p->test, differences);
    return differences ? FAIL : PASS;
}

int main(int argc, char **argv) {
    int baseline = argc == 3 && !strcmp(argv[2], "--check-baseline");
    assert(argc == 2 || baseline);
    int counts[3] = {0}, changed = 0;
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        result r = compare(argv[1], &cases[i]);
        ++counts[r];
        if (r != cases[i].baseline) ++changed;
    }
    printf("WPT subset: %d pass, %d fail, %d skip, %d changes from baseline\n",
           counts[PASS], counts[FAIL], counts[SKIP], changed);
    return (baseline ? changed : counts[FAIL]) ? EXIT_FAILURE : EXIT_SUCCESS;
}
