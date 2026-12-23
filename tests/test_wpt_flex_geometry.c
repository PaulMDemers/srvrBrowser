#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Bounded adapters for pinned fixtures; no WPT JavaScript is executed. */
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static size_t read_fixture(const char *directory, const char *name, char *html, size_t capacity) {
    char path[2048];
    int written = snprintf(path, sizeof path, "%s/%s", directory, name);
    assert(written > 0 && (size_t)written < sizeof path);
    FILE *f = fopen(path, "rb");
    assert(f);
    size_t length = fread(html, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    html[length] = 0;
    return length;
}
static const sb_command *fill(const sb_view *v, size_t node, uint32_t color) {
    for (size_t i = 0; i < v->layout.count; ++i) {
        const sb_command *c = &v->layout.commands[i];
        if (c->node == node && c->op == SB_FILL && c->color == color) return c;
    }
    return NULL;
}
static int reverse_gap(const char *directory) {
    char html[8192];
    size_t length = read_fixture(directory, "column-reverse-gap.html", html, sizeof html);
    assert(strstr(html, "data-expected-height=\"40\""));
    const char *cursor = html;
    const char *metadata[] = {"data-offset-y=\"30\"", "data-offset-y=\"15\"",
                              "data-offset-y=\"0\""};
    for (size_t i = 0; i < 3; ++i) {
        cursor = strstr(cursor, metadata[i]);
        assert(cursor);
        cursor += strlen(metadata[i]);
    }
    assert(!strstr(cursor, "data-offset-y="));
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 200));
    size_t flex = 0, items[3], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].classes, "flexbox")) flex = i;
    assert(flex);
    for (size_t i = v->doc.nodes[flex].first; i; i = v->doc.nodes[i].next) {
        if (!v->doc.nodes[i].tag) continue;
        assert(count < 3);
        items[count++] = i;
    }
    assert(count == 3);
    int errors = 0;
    const int offsets[] = {30, 15, 0};
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, zoom * 100));
        const sb_command *box = fill(v, flex, 0x0000ff);
        if (!box || box->h != 40 * zoom) {
            fprintf(stderr, "column-reverse-gap %d%%: height expected %d got %d\n",
                    zoom * 100, 40 * zoom, box ? box->h : -1);
            ++errors;
        }
        for (size_t i = 0; i < 3; ++i) {
            const sb_command *item = fill(v, items[i], 0x008000);
            if (!box || !item || item->y - box->y != offsets[i] * zoom) {
                fprintf(stderr, "column-reverse-gap %d%% item %zu: offset expected %d got %d\n",
                        zoom * 100, i, offsets[i] * zoom, box && item ? item->y - box->y : -9999);
                ++errors;
            }
        }
    }
    sb_view_destroy(v);
    return errors;
}

static int annotated(const char *directory, const char *name, int width) {
    char html[32768];
    size_t length = read_fixture(directory, name, html, sizeof html);
    struct expected { int w, h, x, y; } expected[72];
    const char *cursor = html;
    size_t count = 0;
    while ((cursor = strstr(cursor, "data-expected-width=\"")) != NULL) {
        assert(count < sizeof expected / sizeof expected[0]);
        struct expected *e = &expected[count++];
        assert(sscanf(cursor, "data-expected-width=\"%d\" data-expected-height=\"%d\" "
                              "data-offset-x=\"%d\" data-offset-y=\"%d\"",
                      &e->w, &e->h, &e->x, &e->y) == 4);
        ++cursor;
    }
    assert(count == sizeof expected / sizeof expected[0]);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, width));
    size_t found = 0;
    int errors = 0;
    for (size_t i = 0; i < v->doc.count; ++i) {
        const sb_node *n = &v->doc.nodes[i];
        if (!n->tag) continue;
        uint32_t color;
        if (!strcmp(n->classes, "a")) color = 0x90ee90;
        else if (!strcmp(n->classes, "b")) color = 0xffc0cb;
        else if (!strcmp(n->classes, "c")) color = 0xffa500;
        else if (!strcmp(n->classes, "fixedSizeChild")) color = 0x800080;
        else continue;
        assert(found < count);
        const sb_command *c = fill(v, i, color);
        const struct expected *e = &expected[found];
        /* WPT's browser has the standard 8px body margin; this engine uses 0. */
        if (!c || c->w != e->w || c->h != e->h || c->x + 8 != e->x || c->y + 8 != e->y) {
            if (errors < 8)
                fprintf(stderr, "%s item %zu (%s): expected %d,%d %dx%d got %d,%d %dx%d\n",
                        name, found, n->classes, e->x, e->y, e->w, e->h,
                        c ? c->x + 8 : -9999, c ? c->y + 8 : -9999,
                        c ? c->w : -1, c ? c->h : -1);
            ++errors;
        }
        ++found;
    }
    if (found != count) {
        fprintf(stderr, "%s: expected %zu annotated elements, found %zu\n", name, count, found);
        ++errors;
    }
    printf("%s: %zu annotated elements, %d mismatches\n", name, found, errors);
    sb_view_destroy(v);
    return errors;
}

/* Three upstream flex containers exercise column, row and padded row margins.
 * Read WPT's size expectations; compare positions against the content clip. */
static int percent_margins(const char *directory) {
    char html[8192];
    size_t length = read_fixture(directory, "percentage-margins-001.html", html, sizeof html);
    struct { int w, h; } expected[6];
    const char *cursor = html;
    size_t count = 0;
    while ((cursor = strstr(cursor, "data-expected-width=")) != NULL) {
        assert(count < 6);
        assert(sscanf(cursor, "data-expected-width=%d data-expected-height=%d",
                      &expected[count].w, &expected[count].h) == 2);
        ++count;
        ++cursor;
    }
    assert(count == 6);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 800));
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        count = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *node = &v->doc.nodes[i];
            if (!node->tag || strcmp(node->classes, "flexbox")) continue;
            assert(count < 3);
            size_t children[2], found = 0;
            for (size_t j = node->first; j; j = v->doc.nodes[j].next) {
                if (!v->doc.nodes[j].tag) continue;
                assert(found < 2);
                children[found++] = j;
            }
            assert(found == 2);
            const sb_command *box = NULL;
            for (size_t j = 0; j < v->layout.count; ++j)
                if (v->layout.commands[j].node == i && v->layout.commands[j].op == SB_PUSH_CLIP) {
                    box = &v->layout.commands[j];
                    break;
                }
            const sb_command *first = fill(v, children[0], 0xffa500);
            const sb_command *second = fill(v, children[1], 0xffa500);
            if (!box || !first || !second ||
                box->w != 400 * scale || box->h != 300 * scale ||
                first->x != box->x + 40 * scale || first->y != box->y + 40 * scale ||
                first->w != expected[count * 2].w * scale || first->h != expected[count * 2].h * scale ||
                second->x != box->x + (count == 0 ? 40 : 355) * scale ||
                second->y != box->y + (count == 0 ? 255 : 40) * scale ||
                second->w != expected[count * 2 + 1].w * scale ||
                second->h != expected[count * 2 + 1].h * scale) {
                fprintf(stderr, "percentage-margins-001: case %zu at %d%% geometry mismatch\n", count, scale * 100);
                ++errors;
            }
            ++count;
        }
        assert(count == 3);
    }
    sb_view_destroy(v);
    return errors;
}

/* The original references use inline-block. Read the flex fixtures directly
 * and check each item's colored border box and its text-independent spacing. */
static int percent_basis(const char *directory, const char *name, int parent_width, int item_width) {
    char html[8192];
    size_t length = read_fixture(directory, name, html, sizeof html);
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, html, length) && !sb_view_layout(v, 800));
    size_t container = 0, items[4], count = 0;
    for (size_t i = 0; i < v->doc.count; ++i)
        if (v->doc.nodes[i].tag && !strcmp(v->doc.nodes[i].tag, "div")) {
            assert(!container);
            container = i;
        }
    assert(container);
    for (size_t i = v->doc.nodes[container].first; i; i = v->doc.nodes[i].next) {
        if (!v->doc.nodes[i].tag) continue;
        assert(count < 4 && !strcmp(v->doc.nodes[i].tag, "span"));
        items[count++] = i;
    }
    assert(count == 4);
    const uint32_t colors[] = {0xffff00, 0xffc0cb, 0xadd8e6, 0x808080};
    int errors = 0;
    for (int zoom = 1; zoom <= 2; ++zoom) {
        assert(!sb_view_set_zoom(v, 100 * zoom) && !sb_view_layout(v, 800 * zoom));
        const sb_command *box = fill(v, container, 0x0000ff);
        if (!box || box->w != (parent_width + 2) * zoom || box->h != 130 * zoom) {
            fprintf(stderr, "%s at %d%%: container geometry mismatch\n", name, 100 * zoom);
            ++errors;
        }
        for (size_t i = 0; i < 4; ++i) {
            const sb_command *item = fill(v, items[i], colors[i]);
            if (!box || !item || item->x != box->x + (1 + (int)i * item_width) * zoom ||
                item->y != box->y + 17 * zoom || item->w != item_width * zoom || item->h != 96 * zoom) {
                fprintf(stderr, "%s at %d%%: item %zu geometry mismatch\n", name, 100 * zoom, i);
                ++errors;
            }
        }
    }
    sb_view_destroy(v);
    return errors;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    int errors = reverse_gap(argv[1]);
    errors += percent_margins(argv[1]);
    errors += percent_basis(argv[1], "flexbox_flex-0-0-Npercent.html", 640, 128);
    errors += percent_basis(argv[1], "flexbox_flex-0-1-Npercent.html", 640, 128);
    errors += percent_basis(argv[1], "flexbox_flex-0-1-Npercent-shrink.html", 192, 48);
    const struct { const char *name; int width; } fixtures[] = {
        {"align-content-vert-001a.html", 240}, {"align-content-vert-001b.html", 240},
        {"align-content-vert-002.html", 240}, {"align-content-horiz-001a.html", 800},
        {"align-content-horiz-001b.html", 800}, {"align-content-horiz-002.html", 800}
    };
    for (size_t i = 0; i < sizeof fixtures / sizeof fixtures[0]; ++i)
        errors += annotated(argv[1], fixtures[i].name, fixtures[i].width);
    if (errors) fprintf(stderr, "%d geometry mismatches total\n", errors);
    else puts("WPT flex geometry passed");
    return errors ? 1 : 0;
}
