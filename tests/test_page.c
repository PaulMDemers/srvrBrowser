#include "core/internal.h"
#include <assert.h>
#include <srvr_browser/srvrui.h>
#include <stdio.h>
#include <stdlib.h>

/* Visible in verbose CTest output. Keep the intermediate stages readable
 * when a fixture changes or a pixel check fails. */
static void dump_tree(const sb_document *doc, size_t index, int depth) {
    const sb_node *node = &doc->nodes[index];
    const sb_style *style = &node->style;
    const char *display[] = {"inline", "block", "none"};
    if (node->tag) {
        printf("%*s[%zu] <%s> %s %dpx #%06x padding(TRBL)=%d %d %d %d\n", depth * 2, "",
               index, node->tag, display[style->display], style->font_size, (unsigned)style->color,
               style->padding[0], style->padding[1], style->padding[2], style->padding[3]);
    } else if (node->text[strspn(node->text, " \t\n\r\f")]) {
        printf("%*s[%zu] %s\n", depth * 2, "", index, node->text);
    }
    for (size_t child = node->first; child; child = doc->nodes[child].next)
        dump_tree(doc, child, depth + 1);
}

static const sb_command *word(sb_view *v, const char *text) {
    for (size_t i = 0; i < v->layout.count; i++) {
        const sb_command *cmd = &v->layout.commands[i];
        if (cmd->op == SB_TEXT && !strcmp(cmd->text, text))
            return cmd;
    }
    return NULL;
}

static void raster(sb_view *v, int w, int h, unsigned scale, int scroll) {
    int stride = (w + 11) * (int)scale, rows = (h + 6) * (int)scale;
    size_t bytes = (size_t)rows * stride * sizeof(uint32_t);
    uint32_t *full = malloc(bytes), *tiles = malloc(bytes);
    assert(full && tiles);
    memset(full, 0xaa, bytes);
    memset(tiles, 0xaa, bytes);
    struct desk_canvas a, b;
    struct desk_rect frame = {3, 2, w, h};
    assert(!desk_canvas_init_scaled(&a, full, w + 6, h + 6, stride, scale));
    assert(!desk_canvas_init_scaled(&b, tiles, w + 6, h + 6, stride, scale));
    assert(!sb_srvrui_paint(v, &a, frame, scroll));
    for (int y = 0; y < b.height; y += 39) {
        for (int x = 0; x < b.width; x += 61) {
            desk_clip(&b, (struct desk_rect){x, y, 61, 39});
            struct desk_rect before = b.clip;
            assert(!sb_srvrui_paint(v, &b, frame, scroll));
            assert(!memcmp(&before, &b.clip, sizeof(before)));
        }
    }
    assert(!memcmp(full, tiles, bytes));
    int ink = 0, accent = 0;
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < stride; x++) {
            uint32_t color = full[y * stride + x];
            int px = x / (int)scale - frame.x, py = y / (int)scale - frame.y;
            if (px < 0 || px >= w || py < 0 || py >= h) {
                assert(color == 0xaaaaaaaa);
                continue;
            }
            int line = py + scroll;
            uint32_t bg = line < 81 ? 0x17324d : line < sb_view_height(v) ? 0xeaf2ef : 0xffffff;
            if (px < 16 || px >= w - 16 || line >= sb_view_height(v))
                assert(color == bg);
            if (color != bg)
                ink++;
            if (color == 0xa33f2b)
                accent++;
        }
    }
    assert(ink > 100 && (scroll || accent > 0));
    free(full);
    free(tiles);
}

static void canvas_case(sb_view *v, const char *html, int width, int scroll, uint32_t top,
                        uint32_t bottom) {
    uint32_t pixels[64 * 64];
    struct desk_canvas canvas;
    assert(width > 0 && width <= 64);
    assert(!sb_view_load_html(v, html, strlen(html)));
    assert(!sb_view_layout(v, width));
    assert(!desk_canvas_init(&canvas, pixels, width, 64, width));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, scroll));
    assert(pixels[width - 1] == top);
    assert(pixels[63 * width + width - 1] == bottom);
}

static void canvas_backgrounds(sb_view *v) {
    canvas_case(v, "<p>plain</p>", 40, 0, 0xffffff, 0xffffff);
    canvas_case(v, "<style>html{background-color:#112233}</style><p>short</p>", 40, 0, 0x112233,
                0x112233);
    canvas_case(v, "<style>body{background-color:#445566}</style><p>short</p>", 40, 0, 0x445566,
                0x445566);
    canvas_case(v, "<style>body{background-color:#445566}</style><p>short</p>", 40, 999, 0x445566,
                0x445566);
    canvas_case(v,
                "<style>html{background-color:#112233}body{background-color:#445566}"
                "p{height:10px}</style><p></p>",
                40, 0, 0x445566, 0x112233);
    canvas_case(v, "<style>body{display:none;background-color:#445566}</style><p>short</p>", 40, 0,
                0xffffff, 0xffffff);
    canvas_case(v,
                "<style>html{display:none;background-color:#112233}"
                "body{background-color:#445566}</style><p>short</p>",
                40, 0, 0xffffff, 0xffffff);
    canvas_case(v,
                "<style>body{background-color:#112233}"
                "@media (max-width:40px){body{background-color:#abcdef}}</style><p>short</p>",
                40, 0, 0xabcdef, 0xabcdef);
    assert(!sb_view_layout(v, 41));
    {
        uint32_t pixels[41 * 64];
        struct desk_canvas canvas;
        assert(!desk_canvas_init(&canvas, pixels, 41, 64, 41));
        assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
        assert(pixels[63 * 41 + 40] == 0x112233);
    }
}

static void hidden_elements(sb_view *v) {
    const char *html = "<style>.shown{display:block}</style>"
                       "<div hidden>secret <a href='#hidden'>hiddenlink</a></div>"
                       "<p hidden=false>missing</p>"
                       "<div hidden class=shown>revealed <a href='#shown'>shownlink</a></div>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 320));
    assert(!word(v, "secret") && !word(v, "hiddenlink") && !word(v, "missing"));
    assert(word(v, "revealed") && word(v, "shownlink"));
    size_t link = sb_view_focus_next(v, 0);
    assert(link && link == word(v, "shownlink")->link);
    assert(sb_view_focus_next(v, 0) == link);
}

static void textarea_text(sb_view *v) {
    const char *html = "<textarea>\nvisible <style>p{display:none}</style> "
                       "<link href=x> <script>bad()</script> &amp; text</textarea>"
                       "<p>after</p>";
    assert(!sb_view_load_html(v, html, strlen(html)) && !sb_view_layout(v, 320));
    assert(word(v, "visible <style>p{display:none}</style> <link href=x> "
                   "<script>bad()</script> & text") && word(v, "after"));
    assert(!sb_view_focus_next(v, 0));
    for (size_t i = 0; i < v->doc.count; ++i) {
        const char *tag = v->doc.nodes[i].tag;
        assert(!tag || (strcmp(tag, "style") && strcmp(tag, "link") && strcmp(tag, "script")));
    }
}

int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    char html[4096];
    assert(file);
    size_t length = fread(html, 1, sizeof(html), file);
    assert(feof(file) && !ferror(file));
    fclose(file);
    sb_view *v = sb_srvrui_create(NULL);
    assert(v && !sb_view_load_html(v, html, length));
    memset(html, 0, sizeof(html));
    assert(!strcmp(sb_view_title(v), "Field Notes"));
    dump_tree(&v->doc, 0, 0);
    for (int pass = 0; pass < 3; pass++) {
        int narrow = pass != 1;
        int w = narrow ? 320 : 800, h = narrow ? 240 : 600;
        assert(!sb_view_layout(v, w));
        printf("viewport %dx%d, page height %d, %zu paint commands\n", w, h, sb_view_height(v),
               v->layout.count);
        assert(word(v, "Field") && word(v, "Srvr") && word(v, "the") && word(v, "from") &&
               word(v, "Twelve") && word(v, "One"));
        assert(sb_view_height(v) == (narrow ? 443 : 421));
        assert(word(v, "Field")->x == 16 && word(v, "Field")->y == 16);
        assert(word(v, "Srvr")->color == 0xa33f2b && word(v, "&"));
        assert(!word(v, "hidden.") && !word(v, "This"));
        assert(word(v, "the")->y - word(v, "from")->y == (narrow ? 22 : 0));
        assert(word(v, "Twelve")->y - word(v, "One")->y == 11 * 22);
        for (unsigned s = 1; s <= 2; s++) {
            raster(v, w, h, s, 0);
            if (narrow)
                raster(v, w, h, s, 203);
        }
        assert(!sb_view_layout(v, w) && v->parses == 1 && v->reflows == (unsigned)pass + 1);
    }
    const char *changed =
        "<style>p{padding:8px;background-color:#103050}</style>"
        "<script>bad()</script><img src='https://example.invalid/a'><p>abcdefghijklmno</p>";
    assert(!sb_view_load_html(v, changed, strlen(changed)));
    assert(!sb_view_layout(v, 48) && sb_view_height(v) == 38 && !word(v, "bad()"));
    uint32_t pixels[48 * 38];
    struct desk_canvas canvas;
    assert(!desk_canvas_init(&canvas, pixels, 48, 38, 48));
    assert(!sb_srvrui_paint(v, &canvas, canvas.clip, 0));
    for (int y = 0; y < 38; y++)
        for (int x = 40; x < 48; x++)
            assert(pixels[y * 48 + x] == 0x103050);
    canvas_backgrounds(v);
    hidden_elements(v);
    textarea_text(v);
    sb_view_destroy(v);
    return 0;
}
