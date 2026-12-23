/* Preload the same assets used by the Cocoa smoke. No filesystem calls
 * during navigation. This consumer uses only the public embedding API. */
#include <srvr_browser/site.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *paths[] = {"index.html", "notes/field notes.html", "notes/light.html",
                              "shared.css", "assets/landscape.bmp", "framing.html", "ridge.html"};
enum { FILE_COUNT = sizeof(paths) / sizeof(paths[0]) };
static unsigned char files[FILE_COUNT][65536];
static size_t lengths[FILE_COUNT];

static void visit(sb_site *site, const char *href) {
    int status = sb_site_open(site, href, 0);
    while (status == 1) {
        sb_request r;
        assert(sb_site_next(site, &r));
        unsigned i = 0;
        while (i < FILE_COUNT && strcmp(r.path, paths[i])) ++i;
        if (i == FILE_COUNT) assert(!strcmp(r.path, "assets/missing.bmp"));
        status = sb_site_complete(site, &r, i < FILE_COUNT ? files[i] : NULL,
                                  i < FILE_COUNT ? lengths[i] : 0);
    }
    assert(status == 0);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    for (unsigned i = 0; i < FILE_COUNT; i++) {
        char path[4096];
        int n = snprintf(path, sizeof(path), "%s/%s", argv[1], paths[i]);
        assert(n > 0 && (size_t)n < sizeof(path));
        FILE *file = fopen(path, "rb");
        assert(file);
        lengths[i] = fread(files[i], 1, sizeof(files[i]), file);
        assert(lengths[i] && feof(file) && !ferror(file));
        fclose(file);
    }
    sb_view *v = sb_srvrui_create(NULL);
    sb_site *s = sb_site_create(v);
    assert(s);
    visit(s, "index.html");
    assert(!sb_view_layout(v, 320) && !*sb_site_message(s));
    int height = sb_view_height(v);
    assert(!strcmp(sb_view_title(v), "Still / Field Journal"));
    visit(s, "notes/field%20notes.html");
    assert(!strcmp(sb_view_title(v), "The Long Way Around / Still"));
    assert(!*sb_site_message(s));
    visit(s, "light.html");
    assert(!strcmp(sb_view_title(v), "A Room Full of Afternoon / Still"));
    assert(strstr(sb_site_message(s), "Image"));
    visit(s, "../index.html");
    assert(sb_view_height(v) == height && !*sb_site_message(s));
    visit(s, "framing.html");
    assert(!strcmp(sb_view_title(v), "Framing the hills / Still") && !*sb_site_message(s));
    visit(s, "#crop");
    assert(sb_site_scroll(s) > 0 && sb_site_scroll(s) == sb_view_fragment_y(v, "#crop"));
    visit(s, "ridge.html");
    assert(!strcmp(sb_view_title(v), "West Ridge / Still") && !*sb_site_message(s));
    assert(sb_view_find(v, "Route\n4.2 km loop\nPLATE 04", 0));
    visit(s, "#route");
    assert(sb_site_scroll(s) > 0 && sb_site_scroll(s) == sb_view_fragment_y(v, "#route"));
    visit(s, "index.html");
    assert(sb_view_height(v) == height && !*sb_site_message(s));
    sb_site_destroy(s);
    sb_view_destroy(v);
    return 0;
}
