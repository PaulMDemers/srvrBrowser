#include "core/url.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void good(const char *base, const char *href, const char *want) {
    char out[256];
    assert(sb_resolve_path(base, href, out, sizeof(out)) == 0);
    assert(!strcmp(out, want));
}
static void bad(const char *base, const char *href) {
    char out[256];
    assert(sb_resolve_path(base, href, out, sizeof(out)) == -1);
}
int main(void) {
    char tiny[2];
    good("docs/page.html", "../hello%20world.html?q=x#top", "hello world.html");
    good("docs/page.html", "#part", "docs/page.html");
    good("docs/page.html", "?q=1", "docs/page.html");
    good("docs/page.html", "/caf%C3%A9/x+z", "caf\xc3\xa9/x+z");
    good("docs/page.html", "%252e%252e/hi", "docs/%2e%2e/hi");
    good("docs/page.html", "%2e%2E/one", "one");
    good("", "a/b", "a/b");
    bad("", "../a");
    bad("x/y", "../../a");
    bad("", "https://example.com/a");
    bad("", "//host/a");
    bad("", "%2fetc");
    bad("", "a%5cb");
    bad("", "%00");
    bad("", "%ff");
    bad("", "%c0%af");
    bad("", "%x1");
    bad("", "%2");
    bad("../bad", "a");
    bad("/bad", "a");
    assert(sb_resolve_path("", "long", tiny, sizeof(tiny)) == -1);
    puts("URL tests passed");
    return 0;
}
