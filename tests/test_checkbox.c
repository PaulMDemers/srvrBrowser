#include "core/internal.h"
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include "reading_sweep.h"

/* A pitched backing store with an inset viewport and a nonzero scroll. */
enum { W = 128, H = 96, STRIDE = W * 2 + 7, GUARD = 0x9a81b3 };
static uint32_t pixels[STRIDE * H * 2];
static const struct desk_rect frame = {5, 3, 112, 84};

static const sb_command *box_at(const sb_view *v, unsigned index) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *cmd = &v->layout.commands[i];
        if (cmd->op == SB_CHECKBOX && !index--) return cmd;
    }
    assert(0);
    return NULL;
}

static void check_mark(int side, int marked[54][54], int count) {
    /* The check should have a continuous stroke even at fractional zoom. */
    int queue[54 * 54], head = 0, tail = 0;
    assert(count >= 4);
    for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) {
        if (!tail && marked[y][x]) {
            queue[tail++] = y * side + x;
            marked[y][x] = 0;
        }
    }
    while (head < tail) {
        int at = queue[head++], x = at % side, y = at / side;
        for (int j = y - 1; j <= y + 1; j++) for (int i = x - 1; i <= x + 1; i++) {
            if (j < 0 || i < 0 || j >= side || i >= side || !marked[j][i]) continue;
            queue[tail++] = j * side + i;
            marked[j][i] = 0;
        }
    }
    if (tail != count) fprintf(stderr, "Broken check at %dpx, %d of %d connected\n", side, tail, count);
    assert(tail == count);
}

static void paint(sb_view *v, int density, bool focused, bool checked) {
    const sb_command *c = box_at(v, 0);
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, W, H, STRIDE, density));
    for (size_t i = 0; i < sizeof pixels / sizeof *pixels; ++i) pixels[i] = GUARD;
    int scroll = c->y - 3, left = frame.x + c->x, top = frame.y + 3;
    int side = (18 * sb_view_zoom(v) + 50) / 100;
    assert(scroll >= 0 && c->w == side && c->h == side && side <= 54);
    assert(!sb_srvrui_paint(v, &canvas, frame, scroll));
    int marked[54][54] = {{0}}, count = 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int dx = x - left, dy = y - top;
        bool inside = dx >= 0 && dx < side && dy >= 0 && dy < side;
        size_t hit = sb_srvrui_target_at(v, frame, scroll, x, y);
        if (hit != (inside ? c->node : 0))
            fprintf(stderr, "zoom=%d box=%d,%d %d at %d,%d hit=%zu\n",
                    sb_view_zoom(v), left, top, side, x, y, hit);
        assert(hit == (inside ? c->node : 0));
        assert(!sb_srvrui_link_at(v, frame, scroll, x, y));
        uint32_t *pixel = pixels + y * density * STRIDE + x * density;
        if (density == 2)
            assert(pixel[0] == pixel[1] && pixel[0] == pixel[STRIDE] && pixel[0] == pixel[STRIDE + 1]);
        if (x < frame.x || x >= frame.x + frame.w || y < frame.y || y >= frame.y + frame.h)
            assert(*pixel == GUARD);
        else if (!inside) assert(*pixel == 0xffffff);
        else {
            int edge = (side + 17) / 18;
            int d = dx < dy ? dx : dy;
            if (d > side - dx - 1) d = side - dx - 1;
            if (d > side - dy - 1) d = side - dy - 1;
            if (d < edge) assert(*pixel == (focused ? 0x102a43 : checked ? 0x164b8f : 0x475569));
            else if (focused && d < 2 * edge) assert(*pixel == 0xffdc77);
            else if (!checked) assert(*pixel == 0xffffff);
            else if (*pixel == 0xffffff) { marked[dy][dx] = 1; ++count; }
            else assert(*pixel == 0x205ca8);
        }
    }
    if (checked) check_mark(side, marked, count);
}

static void check_fixture(const char *path) {
    char html[8192], original[8192];
    FILE *file = fopen(path, "rb");
    assert(file);
    size_t size = fread(html, 1, sizeof html, file);
    assert(size && feof(file) && !ferror(file));
    fclose(file);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, size) && !sb_view_layout(v, 800));
    const char *phrase = "warm layer and a notebook";
    assert(strlen(sb_view_text(v)) < sizeof original && sb_view_find(v, phrase, 0));
    strcpy(original, sb_view_text(v));
    size_t target = box_at(v, 0)->node;
    assert(!sb_view_focus(v, target) && !sb_view_activate(v, target) && sb_view_checked(v, target) == 1);
    sweep_reading_page(v, original, phrase);
    sb_view_destroy(v);
}

int main(int argc, char **argv) {
    assert(argc == 1 || (argc == 3 && !strcmp(argv[2], "--sweep")));
    if (argc == 3) check_fixture(argv[1]);
    const char *page = "<form style='padding:8px'><input type=checkbox></form>";
    static const int zooms[] = {50, 67, 75, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300};
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, page, strlen(page)) && !sb_view_layout(v, frame.w));
    size_t target = box_at(v, 0)->node;
    for (size_t i = 0; i < sizeof zooms / sizeof *zooms; i++) {
        assert(!sb_view_set_zoom(v, zooms[i]));
        unsigned reflows = v->reflows;
        for (int scale = 1; scale <= 2; ++scale) {
            paint(v, scale, false, false);
            assert(sb_view_focus_next(v, 0) == target);
            paint(v, scale, true, false);
            assert(!sb_view_activate(v, target));
            paint(v, scale, true, true);
            assert(!sb_view_focus(v, 0));
            paint(v, scale, false, true);
            assert(!sb_view_activate(v, target));
        }
        assert(v->reflows == reflows && v->parses == 1);
    }
    /* At 300%, two 24px insets leave just 48px for the 54px square.
     * The clipped six columns must be absent from both paint and hit tests. */
    assert(!sb_view_layout(v, 96));
    const sb_command *clipped = box_at(v, 0);
    assert(clipped->x == 24 && clipped->w == 54);
    assert(sb_view_target_at(v, 71, clipped->y) == target);
    assert(!sb_view_target_at(v, 72, clipped->y));
    struct desk_canvas canvas;
    assert(!desk_canvas_init_scaled(&canvas, pixels, 96, H, STRIDE, 1));
    assert(!sb_srvrui_paint(v, &canvas, (struct desk_rect){0, 0, 96, H}, 0));
    assert(pixels[clipped->y * STRIDE + 71] == 0x475569);
    assert(pixels[clipped->y * STRIDE + 72] == 0xffffff);
    assert(!sb_view_set_zoom(v, 100));
    page = "<div style='height:8px; overflow:clip'><input type=checkbox><br>"
           "<input type=checkbox></div><input type=checkbox disabled checked>";
    assert(!sb_view_load_html(v, page, strlen(page)));
    const sb_command *shown = box_at(v, 0), *hidden = box_at(v, 1), *disabled = box_at(v, 2);
    assert(sb_view_target_at(v, 0, 7) == shown->node && !sb_view_target_at(v, 0, 8));
    assert(sb_view_focus_next(v, 0) == shown->node && sb_view_focus_next(v, 0) == shown->node);
    assert(sb_view_focus(v, hidden->node) == -1 && sb_view_activate(v, hidden->node) == -1);
    assert(sb_view_checked(v, disabled->node) == 1 && sb_view_activate(v, disabled->node) == -1);
    assert(!sb_view_target_at(v, disabled->x, disabled->y));
    page = "<div style='position:relative'><input type=checkbox>"
           "<div style='position:absolute;top:0;left:0;width:9px;height:18px;background:red'></div></div>";
    assert(!sb_view_load_html(v, page, strlen(page)));
    assert(!sb_view_target_at(v, 8, 3) && sb_view_target_at(v, 9, 3) == box_at(v, 0)->node);
    sb_view_destroy(v);
    puts("Checkbox pixels, clipping, hit testing and zoom passed");
    return 0;
}
