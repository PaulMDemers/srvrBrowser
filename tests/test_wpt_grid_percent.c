#include "core/internal.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Static adapter: replace the original stylesheet link with its exact pinned
 * contents, in place. WPT's JavaScript harness is not executed. */
static size_t read_file(const char *root, const char *path, char *out, size_t capacity) {
    char filename[2048];
    int n = snprintf(filename, sizeof filename, "%s/%s", root, path);
    assert(n > 0 && (size_t)n < sizeof filename);
    FILE *f = fopen(filename, "rb");
    assert(f);
    size_t length = fread(out, 1, capacity - 1, f);
    assert(feof(f) && !ferror(f));
    fclose(f);
    out[length] = 0;
    return length;
}
static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    return (sb_metrics){(int)strlen(text) * 5, size, 4};
}
static const sb_command *clip(const sb_view *v, size_t node) {
    for (size_t i = 0; i < v->layout.count; ++i)
        if (v->layout.commands[i].node == node && v->layout.commands[i].op == SB_PUSH_CLIP)
            return &v->layout.commands[i];
    return NULL;
}
int main(int argc, char **argv) {
    assert(argc == 2); /* argv[1]: third_party/wpt */
    char html[16384], css[16384], adapted[32768];
    size_t length = read_file(argv[1], "css/css-grid/layout-algorithm/"
                              "grid-percentage-tracks-container-margin-border-padding-001.html",
                              html, sizeof html);
    size_t css_length = read_file(argv[1], "css/support/grid.css", css, sizeof css);
    struct expected { int w, h; } expected[48];
    const char *cursor = html;
    size_t count = 0;
    while ((cursor = strstr(cursor, "data-expected-width=\""))) {
        assert(count < 48);
        assert(sscanf(cursor, "data-expected-width=\"%d\" data-expected-height=\"%d\"",
                      &expected[count].w, &expected[count].h) == 2);
        ++count;
        ++cursor;
    }
    assert(count == 48);
    const char *link = "<link rel=\"stylesheet\" href=\"/css/support/grid.css\">";
    const char *where = strstr(html, link);
    assert(where && !strstr(where + strlen(link), link));
    size_t prefix = (size_t)(where - html), suffix = length - prefix - strlen(link);
    assert(prefix + 7 + css_length + 8 + suffix < sizeof adapted);
    memcpy(adapted, html, prefix);
    memcpy(adapted + prefix, "<style>", 7);
    memcpy(adapted + prefix + 7, css, css_length);
    memcpy(adapted + prefix + 7 + css_length, "</style>", 8);
    memcpy(adapted + prefix + 7 + css_length + 8, where + strlen(link), suffix);
    size_t adapted_length = prefix + 7 + css_length + 8 + suffix;
    adapted[adapted_length] = 0;
    sb_view *v = sb_view_create(measure, NULL, NULL);
    assert(v && !sb_view_load_html(v, adapted, adapted_length));
    int errors = 0;
    for (int scale = 1; scale <= 2; ++scale) {
        assert(!sb_view_set_zoom(v, scale * 100) && !sb_view_layout(v, 800 * scale));
        size_t grids = 0, item = 0;
        for (size_t i = 0; i < v->doc.count; ++i) {
            const sb_node *node = &v->doc.nodes[i];
            if (!node->tag || strcmp(node->tag, "div") ||
                strncmp(node->classes, "grid", 4) ||
                (node->classes[4] && node->classes[4] != ' ')) continue;
            ++grids;
            const sb_command *parent = clip(v, i);
            assert(parent);
            int x = 0, y = 0;
            size_t local = 0;
            for (size_t child = node->first; child; child = v->doc.nodes[child].next) {
                if (!v->doc.nodes[child].tag) continue;
                assert(!strcmp(v->doc.nodes[child].tag, "div") && item < 48 && local < 6);
                const sb_command *box = clip(v, child);
                const struct expected *e = &expected[item];
                if (!box || box->w != e->w * scale || box->h != e->h * scale ||
                    box->x != parent->x + x * scale || box->y != parent->y + y * scale) {
                    fprintf(stderr, "grid %zu item %zu at %d%%: expected offset %d,%d size %dx%d, got %d,%d %dx%d\n",
                            grids, local, scale * 100, x * scale, y * scale,
                            e->w * scale, e->h * scale,
                            box ? box->x - parent->x : -9999, box ? box->y - parent->y : -9999,
                            box ? box->w : -1, box ? box->h : -1);
                    ++errors;
                }
                x += e->w;
                ++local;
                ++item;
                if (local == 3) { x = 0; y = e->h; }
            }
            assert(local == 6);
        }
        assert(grids == 8 && item == 48);
    }
    sb_view_destroy(v);
    if (errors) fprintf(stderr, "%d percentage-grid geometry mismatches\n", errors);
    else puts("WPT percentage-grid geometry passed at 100% and 200% (48 items each)");
    return errors ? 1 : 0;
}
