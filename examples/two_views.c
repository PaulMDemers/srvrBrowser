/* A small, SDL-free host. Pass a path to save the two panes as a PPM image.
 * The host owns focus, scrolling and navigation policy; the views own pages. */
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "two_views: %s:%d: %s\n", __FILE__, __LINE__, #condition);             \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

typedef struct {
    sb_view *view;
    struct desk_rect frame;
    int scroll;
} pane;
typedef struct {
    pane panes[2];
    int active;
} host;

static const char left_html[] =
    "<title>Field Guide</title><style>"
    "body {background-color:#f4f6ef;color:#243d38;padding:12px}"
    "h1 {color:#1e594d} a {color:#a6442c}"
    "</style><body><h1>Field Guide</h1>"
    "<p><a href='#details'>Explore the long and winding path to the detailed field notes</a></p>"
    "<p>Keep a record of what you notice.</p>"
    "<p>One<br>Two<br>Three<br>Four<br>Five<br>Six<br>Seven<br>Eight<br>Nine</p>"
    "<h1 id='details'>Field notes</h1><p>Look closer and take your time.</p></body>";
static const char right_html[] =
    "<title>Studio Journal</title><style>"
    "body {background-color:#f8eee4;color:#4a3544;padding:12px}"
    "h1 {color:#784a58} a {color:#205a78}"
    "</style><body><h1>Studio Journal</h1>"
    "<p><a href='#archive'>Open the studio archive and read the complete collection</a></p>"
    "<p><a href='https://example.invalid/'>A request outside this host</a></p>"
    "<p>Light<br>Color<br>Texture<br>Shape<br>Pattern<br>Space<br>Motion<br>Form</p>"
    "<h1 id='archive'>Archive</h1><p>Ideas gathered here.</p></body>";

static void select_pane(host *h, int index) {
    if (h->active != index) {
        CHECK(sb_view_focus_link(h->panes[h->active].view, 0) == 0);
        h->active = index;
    }
}

/* This host permits same-document fragments only. It never opens a file or URL. */
static int activate(pane *p, size_t link) {
    const char *href = sb_view_link_href(p->view, link);
    if (!href || href[0] != '#')
        return 0;
    int y = sb_view_fragment_y(p->view, href);
    if (y < 0)
        return 0;
    int max_scroll = sb_view_height(p->view) - p->frame.h;
    if (max_scroll < 0)
        max_scroll = 0;
    p->scroll = y < max_scroll ? y : max_scroll;
    return 1;
}

static size_t click(host *h, int index, int x, int y) {
    pane *p = &h->panes[index];
    size_t link = sb_srvrui_link_at(p->view, p->frame, p->scroll, x, y);
    if (link) {
        select_pane(h, index);
        CHECK(sb_view_focus_link(p->view, link) == 0);
    }
    return link;
}

/* Find the second visible line of a wrapped link using only public hit tests. */
static size_t wrapped_point(pane *p, int *out_x, int *out_y) {
    size_t link = 0;
    int first_y = -1;
    for (int y = p->frame.y; y < p->frame.y + p->frame.h; ++y) {
        for (int x = p->frame.x; x < p->frame.x + p->frame.w; ++x) {
            size_t hit = sb_srvrui_link_at(p->view, p->frame, p->scroll, x, y);
            if (!hit || strcmp(sb_view_link_href(p->view, hit), "#details") != 0)
                continue;
            if (!link) {
                link = hit;
                first_y = y;
            } else if (hit == link && y >= first_y + 22) {
                *out_x = x;
                *out_y = y;
                return link;
            }
        }
    }
    return 0;
}

static void save_ppm(const char *path, const uint32_t *pixels, int width, int height, int stride) {
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    CHECK(fprintf(f, "P6\n%d %d\n255\n", width, height) > 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint32_t pixel = pixels[y * stride + x];
            unsigned char rgb[3] = {(unsigned char)(pixel >> 16), (unsigned char)(pixel >> 8),
                                    (unsigned char)pixel};
            CHECK(fwrite(rgb, 1, sizeof(rgb), f) == sizeof(rgb));
        }
    }
    CHECK(fclose(f) == 0);
}

int main(int argc, char **argv) {
    enum { WIDTH = 540, HEIGHT = 240, STRIDE = WIDTH + 13 };
    uint32_t pixels[STRIDE * HEIGHT];
    struct desk_canvas canvas;
    host h = {{{NULL, {18, 20, 228, 190}, 0}, {NULL, {290, 30, 224, 180}, 0}}, 0};
    CHECK(argc <= 2);
    h.panes[0].view = sb_srvrui_create(NULL);
    h.panes[1].view = sb_srvrui_create(NULL);
    CHECK(h.panes[0].view && h.panes[1].view);
    CHECK(sb_view_load_html(h.panes[0].view, left_html, strlen(left_html)) == 0);
    CHECK(sb_view_load_html(h.panes[1].view, right_html, strlen(right_html)) == 0);
    CHECK(strcmp(sb_view_title(h.panes[0].view), "Field Guide") == 0);
    CHECK(strcmp(sb_view_title(h.panes[1].view), "Studio Journal") == 0);
    for (int i = 0; i < 2; ++i) {
        CHECK(sb_view_layout(h.panes[i].view, h.panes[i].frame.w + 24) == 0);
        CHECK(sb_view_layout(h.panes[i].view, h.panes[i].frame.w) == 0);
    }
    CHECK(sb_view_fragment_y(h.panes[0].view, "#details") > h.panes[0].frame.h);
    CHECK(sb_view_fragment_y(h.panes[1].view, "#archive") > h.panes[1].frame.h);

    /* Route pointer input through the pane origin and scroll offset. */
    h.panes[0].scroll = 20;
    int x = 0, y = 0;
    size_t wrapped = wrapped_point(&h.panes[0], &x, &y);
    CHECK(wrapped != 0 && click(&h, 0, x, y) == wrapped);
    CHECK(sb_view_focused_link(h.panes[0].view) == wrapped);
    CHECK(activate(&h.panes[0], wrapped));
    int pointer_scroll = h.panes[0].scroll;
    h.panes[0].scroll = 20;
    CHECK(sb_view_focus_link(h.panes[0].view, 0) == 0);
    CHECK(sb_view_focus_next(h.panes[0].view, 0) == wrapped);
    CHECK(activate(&h.panes[0], sb_view_focused_link(h.panes[0].view)));
    CHECK(h.panes[0].scroll == pointer_scroll);

    /* A tab belongs to the active pane; the next link asks for an external URL. */
    select_pane(&h, 1);
    CHECK(sb_view_focused_link(h.panes[0].view) == 0);
    size_t archive = sb_view_focus_next(h.panes[1].view, 0);
    CHECK(archive && strcmp(sb_view_link_href(h.panes[1].view, archive), "#archive") == 0);
    size_t denied = sb_view_focus_next(h.panes[1].view, 0);
    CHECK(denied &&
          strcmp(sb_view_link_href(h.panes[1].view, denied), "https://example.invalid/") == 0);
    int before_height = sb_view_height(h.panes[1].view);
    CHECK(!activate(&h.panes[1], denied));
    CHECK(strcmp(sb_view_title(h.panes[1].view), "Studio Journal") == 0);
    CHECK(sb_view_height(h.panes[1].view) == before_height && h.panes[1].scroll == 0);
    CHECK(sb_view_focus_link(h.panes[1].view, archive) == 0);

    /* Paint both scrolled views, then show both page tops in the optional image. */
    for (int i = 0; i < STRIDE * HEIGHT; ++i)
        pixels[i] = 0xd9e2df;
    CHECK(desk_canvas_init(&canvas, pixels, WIDTH, HEIGHT, STRIDE) == 0);
    CHECK(activate(&h.panes[1], archive));
    CHECK(h.panes[0].scroll > 0 && h.panes[1].scroll > 0);
    CHECK(sb_srvrui_paint(h.panes[0].view, &canvas, h.panes[0].frame, h.panes[0].scroll) == 0);
    CHECK(sb_srvrui_paint(h.panes[1].view, &canvas, h.panes[1].frame, h.panes[1].scroll) == 0);
    h.panes[0].scroll = h.panes[1].scroll = 0;
    CHECK(sb_srvrui_paint(h.panes[0].view, &canvas, h.panes[0].frame, 0) == 0);
    CHECK(sb_srvrui_paint(h.panes[1].view, &canvas, h.panes[1].frame, 0) == 0);
    CHECK(pixels[0] == 0xd9e2df);
    for (int row = 0; row < HEIGHT; ++row)
        for (int col = WIDTH; col < STRIDE; ++col)
            CHECK(pixels[row * STRIDE + col] == 0xd9e2df);
    if (argc == 2)
        save_ppm(argv[1], pixels, WIDTH, HEIGHT, STRIDE);

    /* Destroy either pane and continue using the survivor, including after resize. */
    sb_view_destroy(h.panes[0].view);
    CHECK(activate(&h.panes[1], archive));
    h.panes[1].frame.w -= 30;
    CHECK(sb_view_layout(h.panes[1].view, h.panes[1].frame.w) == 0);
    CHECK(sb_srvrui_paint(h.panes[1].view, &canvas, h.panes[1].frame, h.panes[1].scroll) == 0);
    h.panes[0].view = sb_srvrui_create(NULL);
    CHECK(h.panes[0].view);
    CHECK(sb_view_load_html(h.panes[0].view, left_html, strlen(left_html)) == 0);
    h.panes[0].frame.w -= 18;
    CHECK(sb_view_layout(h.panes[0].view, h.panes[0].frame.w) == 0);
    sb_view_destroy(h.panes[1].view);
    CHECK(sb_view_focus_next(h.panes[0].view, 0) != 0);
    CHECK(sb_srvrui_paint(h.panes[0].view, &canvas, h.panes[0].frame, 0) == 0);
    sb_view_destroy(h.panes[0].view);
    puts("Two independent views passed.");
    return 0;
}
