#include "html/deferred.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check(const char *html, const char *expected) {
    sb_view view = {0};
    view.limits = sb_default_limits();
    sb_document doc = {.arena.view = &view};
    sb_deferred script;
    assert(!sb_parse_deferred(&doc, (const unsigned char *)html, strlen(html), &script));
    if (expected) {
        assert(!script.error && script.count == 1 && !strcmp(script.src[0], expected));
    } else {
        assert(script.error);
    }
    sb_release(&doc.arena);
    assert(!view.used);
}

static void same_tree(const char *html, const char *visible_paragraph) {
    sb_view view = {0};
    view.limits = sb_default_limits();
    sb_document ordinary = {.arena.view = &view}, deferred = {.arena.view = &view};
    sb_deferred script;
    assert(!sb_parse(&ordinary, (const unsigned char *)html, strlen(html)));
    assert(!sb_parse_deferred(&deferred, (const unsigned char *)html, strlen(html), &script));
    assert(ordinary.count == deferred.count);
    size_t paragraphs = 0;
    for (size_t i = 0; i < ordinary.count; ++i) {
        const sb_node *a = &ordinary.nodes[i], *b = &deferred.nodes[i];
        assert((a->tag == NULL) == (b->tag == NULL));
        if (a->tag) assert(!strcmp(a->tag, b->tag));
        assert(!strcmp(a->text, b->text));
        assert(a->parent == b->parent && a->first == b->first && a->next == b->next);
        if (a->tag && !strcmp(a->tag, "p")) {
            ++paragraphs;
            assert(visible_paragraph && a->first && !ordinary.nodes[a->first].tag &&
                   !strcmp(ordinary.nodes[a->first].text, visible_paragraph));
        }
    }
    assert(paragraphs == (visible_paragraph ? 1u : 0u));
    sb_release(&ordinary.arena);
    sb_release(&deferred.arena);
    assert(!view.used);
}

int main(void) {
    check("<script src='app.js' defer></script>", "app.js");
    check("<script src='tag&period;js' defer></script>", "tag.js");
    check("<script src='tag&#46js' defer></script>", "tag.js");
    check("<SCRIPT DEFER='DeFeR' SRC='dir&#x2f;app.js' title='a > b'></SCRIPT>",
          "dir/app.js");
    check("<script src=app.js defer=''> \n\t</script><p>ok</p>", "app.js");
    const char *invalid[] = {
        "<p>no script</p>", "<script defer></script>", "<script src='' defer></script>",
        "<script src=app.js></script>", "<script src=app.js defer async></script>",
        "<script src=app.js defer type=module></script>", "<script src=app.js defer defer></script>", "<script src=a src=b defer></script>",
        "<script src=a defer title=x title=y></script>", "<script src=a defer=notdefer></script>",
        "<script title='one'src=a defer></script>", "<script src=' a' defer></script>",
        "<script src='a ' defer></script>", "<script src='a&#10;b' defer></script>",
        "<script src='a&NewLine;b' defer></script>",
        "<script src=a defer> x </script>", "<script src=a defer>",
        "<script src=a defer/>", "<script src=a defer></script x>",
        "<script src=a defer></script><script src=b async></script>",
        "<base href='/'><script src=a defer></script>",
        "<textarea><script src=a defer></script></textarea>",
        "<template><script src=a defer></script></template>",
        "<svg><script src=a defer></script></svg>",
        "<math><script src=a defer></script></math>",
        "</div title='> <script src=x defer></script>'>",
        "<title>hi</title bogus='> <script src=x defer></script>'>",
        "<div title='one'id=x></div><script src=x defer></script>",
        "<div title='unfinished><script src=x defer></script>",
        "<!unknown '<script src=x defer></script>'>",
        "<!doctype html PUBLIC 'x'><script src=x defer></script>",
        "<?instruction><script src=x defer></script>",
        "<!-- unfinished <script src=x defer></script>",
        "</script><script src=a defer></script>"
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) check(invalid[i], NULL);
    check("<!-- <script src=a defer></script> --><script src=b defer></script>", "b");
    check("<!doctype html><script src=a defer></script>", "a");
    check("<div/><span/>text</span></div><script src=a defer></script>", "a");
    check("<svg/><script src=a defer></script>", NULL);
    check("<script src=a defer /></script>", NULL);
    check("<textarea><script src=inside defer></script></textarea>"
          "<script src=outside defer></script>", NULL);
    {
        sb_view view = {0};
        view.limits = sb_default_limits();
        sb_document doc = {.arena.view = &view};
        sb_deferred scripts;
        const char *html = "<script src=a defer></script><script src=b defer></script>"
                           "<script src=a defer></script>";
        assert(!sb_parse_deferred(&doc, (const unsigned char *)html, strlen(html), &scripts));
        assert(!scripts.error && scripts.count == 3);
        assert(!strcmp(scripts.src[0], "a") && !strcmp(scripts.src[1], "b") &&
               !strcmp(scripts.src[2], "a"));
        sb_release(&doc.arena);
        assert(!view.used);
    }
    {
        const char *tag = "<script src=a defer></script>";
        char html[512] = "";
        for (size_t i = 0; i < SB_DEFERRED_LIMIT; ++i) strcat(html, tag);
        sb_view view = {0};
        view.limits = sb_default_limits();
        sb_document doc = {.arena.view = &view};
        sb_deferred scripts;
        assert(!sb_parse_deferred(&doc, (const unsigned char *)html, strlen(html), &scripts));
        assert(!scripts.error && scripts.count == SB_DEFERRED_LIMIT);
        for (size_t i = 0; i < scripts.count; ++i) assert(!strcmp(scripts.src[i], "a"));
        sb_release(&doc.arena);
        strcat(html, tag);
        doc = (sb_document){.arena.view = &view};
        assert(!sb_parse_deferred(&doc, (const unsigned char *)html, strlen(html), &scripts));
        assert(scripts.error && !strcmp(scripts.error, "deferred script limit exceeded") &&
               scripts.count == SB_DEFERRED_LIMIT);
        sb_release(&doc.arena);
        assert(!view.used);
    }
    same_tree("<script title='> </script> <p>bad' src='a' defer></script><p>good</p>", "good");
    same_tree("<script title='unterminated > <p>bad</script><p>good</p>", NULL);
    same_tree("<script src=a defer></script><script src=b defer></script><p>good</p>", "good");
    same_tree("<div/><span/><p>good</p></span></div><script src=a defer></script>", "good");
    same_tree("<textarea><style>p{display:none}</style><script src=x defer></script></textarea>"
              "<script src=a defer></script><p>good</p>", "good");
    char long_src[1200];
    size_t n = 0;
    memcpy(long_src + n, "<script src='", 13); n += 13;
    memset(long_src + n, 'a', 1024); n += 1024;
    memcpy(long_src + n, "' defer></script>", 17); n += 17;
    long_src[n] = 0;
    check(long_src, NULL);
    puts("deferred script parser passed");
}
