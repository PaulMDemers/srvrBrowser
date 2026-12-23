#include "core/https_url.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void accepted(const char *base, const char *href, const char *expected) {
    char out[4097] = "unchanged";
    assert(sb_https_resolve(8443, base, href, out, sizeof(out)) == 0);
    assert(!strcmp(out, expected));
}
static void denied(const char *base, const char *href) {
    char out[4097] = "unchanged";
    assert(sb_https_resolve(8443, base, href, out, sizeof(out)) == -1);
    assert(!strcmp(out, "unchanged"));
}
int main(void) {
    accepted("", "https://127.0.0.1:8443/index.html", "index.html");
    accepted("news/index.html", "next.html", "news/next.html");
    accepted("news/index.html", "../a%20b/%E6%97%A5.html#section?ignored", "a b/\xe6\x97\xa5.html");
    accepted("news/index.html", "/root/file.html", "root/file.html");
    accepted("news/index.html", "#section?ok", "news/index.html");
    accepted("news/index.html", "one/%2e%2e/two", "news/two");
    accepted("", "a%3Fb%23c%25.html", "a?b#c%.html");
    denied("", "");
    denied("", "#section");
    denied("", "https://127.0.0.1:8443/");
    denied("news/index.html", "https://127.0.0.1:8444/file");
    denied("news/index.html", "https://127.0.0.1/file");
    denied("news/index.html", "https://127.0.0.1:08443/file");
    denied("news/index.html", "https://127.0.0.1:8443.evil/file");
    denied("news/index.html", "http://127.0.0.1:8443/file");
    denied("news/index.html", "HTTPS://127.0.0.1:8443/file");
    denied("news/index.html", "https://localhost:8443/file");
    denied("news/index.html", "https://user@127.0.0.1:8443/file");
    denied("news/index.html", "//127.0.0.1:8443/file");
    denied("news/index.html", "file?query#section");
    denied("news/index.html", "?query");
    denied("news/index.html", "dir/");
    denied("news/index.html", "dir/.");
    denied("news/index.html", "dir/%2e%2E#fragment");
    denied("news/index.html", "../../outside");
    denied("news/index.html", "a//b");
    denied("news/index.html", "a%2fb");
    denied("news/index.html", "a%5cb");
    denied("news/index.html", "a\\b");
    denied("news/index.html", "a%00b");
    denied("news/index.html", "a%1fb");
    denied("news/index.html", "a%7fb");
    denied("news/index.html", "a%ZZb");
    denied("news/index.html", "a%F0%80%80%80");
    denied("news/index.html", "a#\n");
    denied("news/../index.html", "file");
    denied("news/", "file");
    denied("news/\x01index", "file");
    char out[4097];
    assert(sb_https_format(8443, "news/a b/\xe6\x97\xa5?#%.html", out, sizeof(out)) == 0);
    assert(!strcmp(out, "https://127.0.0.1:8443/news/a%20b/%E6%97%A5%3F%23%25.html"));
    char roundtrip[4097];
    assert(sb_https_resolve(8443, "", out, roundtrip, sizeof(roundtrip)) == 0);
    assert(!strcmp(roundtrip, "news/a b/\xe6\x97\xa5?#%.html"));
    assert(sb_https_format(1, "file", out, sizeof(out)) == 0);
    assert(!strcmp(out, "https://127.0.0.1:1/file"));
    assert(sb_https_format(65535, "file", out, sizeof(out)) == 0);
    assert(!strcmp(out, "https://127.0.0.1:65535/file"));
    strcpy(out, "unchanged");
    assert(sb_https_format(0, "file", out, sizeof(out)) == -1 && !strcmp(out, "unchanged"));
    assert(sb_https_format(65536, "file", out, sizeof(out)) == -1 && !strcmp(out, "unchanged"));
    assert(sb_https_format(8443, "../file", out, sizeof(out)) == -1 && !strcmp(out, "unchanged"));
    assert(sb_https_format(8443, "folder/", out, sizeof(out)) == -1 && !strcmp(out, "unchanged"));
    assert(sb_https_format(8443, "file", out, 5) == -1 && !strcmp(out, "unchanged"));
    assert(sb_https_resolve(8443, "", "file", out, 4) == -1 && !strcmp(out, "unchanged"));
    char too_long[4098];
    memset(too_long, 'a', sizeof(too_long));
    too_long[4097] = 0;
    assert(sb_https_format(8443, too_long, out, sizeof(out)) == -1);
    assert(sb_https_resolve(8443, "", too_long, out, sizeof(out)) == -1);
    puts("HTTPS URL tests passed");
    return 0;
}
