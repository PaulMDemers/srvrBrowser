#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "deferred.h"
#include "local.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static sb_metrics measure(void *context, int size, const char *text) {
    (void)context;
    int width = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if ((*p & 0xc0) != 0x80)
            width += 8;
    return (sb_metrics){width, size, 4};
}
static void path(char *out, size_t capacity, const char *root, const char *relative) {
    int n = snprintf(out, capacity, "%s/%s", root, relative);
    assert(n > 0 && (size_t)n < capacity);
}
static void write_file(const char *root, const char *relative, const char *contents) {
    char full[1024];
    path(full, sizeof full, root, relative);
    FILE *file = fopen(full, "wb");
    assert(file);
    size_t length = strlen(contents);
    assert(fwrite(contents, 1, length, file) == length && !fclose(file));
}
static void page(const char *root, const char *name, const char *markup) {
    char full[1024];
    int n = snprintf(full, sizeof full, "pages/%s", name);
    assert(n > 0 && (size_t)n < sizeof full);
    write_file(root, full, markup);
}
static void inspect(sb_view *view, const char *expected_script) {
    sb_script_realm *reader = NULL;
    sb_script_result result;
    assert(sb_script_dom_create(view, expected_script, strlen(expected_script), NULL, &reader,
                                &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(reader, "check", 5, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(reader) == SB_SCRIPT_OK);
}
static void failure(sb_view *view, int root, const char *entry, const sb_script_options *options,
                    sb_script_status expected) {
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_local_load(view, root, entry, 300, options, &realm, &result) == expected &&
           !realm);
    assert(result.message && *result.message);
    sb_script_result_dispose(&result);
}
typedef struct {
    sb_view *view;
    int calls, replace, stop;
} poll_state;
static int cancel_or_replace(void *context) {
    poll_state *state = context;
    ++state->calls;
    if (state->replace && state->calls == 1) {
        const char html[] = "<title>Replacement</title><p id='note'>New</p>";
        assert(!sb_view_load_html(state->view, html, strlen(html)));
        return 0;
    }
    return !state->replace && state->calls >= state->stop;
}

int main(void) {
    char temp[] = "/tmp/srvr-script-local-XXXXXX";
    char *root_path = mkdtemp(temp);
    assert(root_path);
    char full[1024];
    path(full, sizeof full, root_path, "pages");
    assert(!mkdir(full, 0700));
    path(full, sizeof full, root_path, "scripts");
    assert(!mkdir(full, 0700));
    const char app_js[] =
        "let p=document.getElementById('note');"
        "function init(){p.textContent='Ready 東京'; p.className='active';}"
        "queueMicrotask(init);"
        "function check(){return p.textContent==='Ready 東京' && p.className==='active';}"
        "'ignored completion';";
    write_file(root_path, "scripts/my app.js", app_js);
    write_file(root_path, "scripts/microthrow.js",
               "let p=document.getElementById('note'); p.textContent='Changed';"
               "function fail(){throw 2;} queueMicrotask(fail);");
    const char first_js[] =
        "let p=document.getElementById('note'); p.textContent='staged'; let n=0;"
        "function bump(){n=n+1;} queueMicrotask(bump);"
        "function make(){return n===1?'ordered':'wrong';}";
    const char second_js[] = "p.textContent=make();";
    write_file(root_path, "scripts/first.js", first_js);
    write_file(root_path, "scripts/second.js", second_js);
    write_file(root_path, "scripts/empty.js", "");
    write_file(root_path, "scripts/bad.js", "let broken = ;");
    write_file(root_path, "scripts/throw.js", "throw 9;");
    write_file(root_path, "scripts/loop.js", "while(true){};");
    page(root_path, "good.html",
         "<title>Good</title><p id='note'>Before</p><script defer "
         "src='../scripts/my%20app&#x2e;js'></script>");
    page(root_path, "empty.html",
         "<title>Empty</title><p id='note'>Static</p>"
         "<script defer src='../scripts/empty.js'></script>");
    page(root_path, "pair.html",
         "<title>Pair</title><p id='note'>Before</p>"
         "<script defer src='../scripts/first.js'></script>"
         "<script defer src='../scripts/second.js'></script>");
    page(root_path, "pairsyntax.html",
         "<title>Pair syntax</title><p id='note'>Before</p>"
         "<script defer src='../scripts/first.js'></script>"
         "<script defer src='../scripts/bad.js'></script>");
    page(root_path, "pairthrow.html",
         "<title>Pair throw</title><p id='note'>Before</p>"
         "<script defer src='../scripts/first.js'></script>"
         "<script defer src='../scripts/throw.js'></script>");
    page(root_path, "pairmissing.html",
         "<title>Pair missing</title><p id='note'>Before</p>"
         "<script defer src='../scripts/first.js'></script>"
         "<script defer src='../scripts/missing.js'></script>");
    page(root_path, "pairescape.html",
         "<title>Pair escape</title><p id='note'>Before</p>"
         "<script defer src='../scripts/first.js'></script>"
         "<script defer src='../../outside.js'></script>");
    page(root_path, "badmarkup.html",
         "<title>Bad markup</title><p id='note'>Before</p>"
         "<script defer src='../scripts/throw.js'></script>"
         "<script src='../scripts/second.js'></script>");
    const char empty_tag[] = "<script defer src='../scripts/empty.js'></script>";
    char many[1024] = "<title>Many</title><p id='note'>Before</p>";
    for (int i = 0; i < 8; ++i)
        strcat(many, empty_tag);
    page(root_path, "eight.html", many);
    strcat(many, empty_tag);
    page(root_path, "nine.html", many);
    page(root_path, "none.html", "<title>Static</title><p id='note'>Static</p>");
    page(root_path, "inline.html",
         "<title>Inline</title><p id='note'>Static</p><script>1;</script>");
    page(root_path, "nodefer.html",
         "<title>No defer</title><p id='note'>Static</p><script "
         "src='../scripts/my%20app.js'></script>");
    page(root_path, "extra.html",
         "<title>Extra</title><p id='note'>Static</p><script defer src='../scripts/my%20app.js' "
         "type='text/javascript'></script>");
    page(root_path, "multiple.html",
         "<title>Multiple</title><p id='note'>Static</p><script defer "
         "src='../scripts/my%20app.js'></script><script defer "
         "src='../scripts/my%20app.js'></script>");
    page(root_path, "escape.html",
         "<title>Escape</title><p>Static</p><script defer src='../../outside.js'></script>");
    page(
        root_path, "remote.html",
        "<title>Remote</title><p>Static</p><script defer src='https://example.com/x.js'></script>");
    page(root_path, "missing.html",
         "<title>Missing</title><p>Static</p><script defer src='../scripts/missing.js'></script>");
    page(root_path, "symlink.html",
         "<title>Symlink</title><p>Static</p><script defer src='../scripts/link.js'></script>");
    page(root_path, "fragment.html",
         "<title>Fragment</title><p>Static</p><script defer src='#same'></script>");
    page(root_path, "microthrow.html",
         "<title>Microthrow</title><p id='note'>Before</p><script defer "
         "src='../scripts/microthrow.js'></script>");
    page(root_path, "syntax.html",
         "<title>Syntax</title><p>Static</p><script defer src='../scripts/bad.js'></script>");
    page(root_path, "loop.html",
         "<title>Loop</title><p>Static</p><script defer src='../scripts/loop.js'></script>");
    page(root_path, "throw.html",
         "<title>Throw</title><p>Static</p><script defer src='../scripts/throw.js'></script>");
    path(full, sizeof full, root_path, "scripts/link.js");
    assert(!symlink("my app.js", full));
    int root = local_open_root(root_path);
    assert(root >= 0);
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view);
    sb_script_realm *realm = NULL;
    sb_script_result result;
    assert(sb_script_local_load(view, root, "pages/good.html", 300, NULL, &realm, &result) ==
               SB_SCRIPT_OK &&
           realm);
    assert(result.kind == SB_SCRIPT_UNDEFINED && !result.string && result.steps > 0 &&
           result.memory_bytes > 0);
    sb_script_result_dispose(&result);
    failure(view, root, "/pages/good.html", NULL, SB_SCRIPT_INVALID);
    assert(sb_script_realm_call(realm, "check", 5, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(!strcmp(sb_view_title(view), "Good"));
    inspect(view, "function check(){let p=document.getElementById('note'); return "
                  "p.textContent==='Ready 東京' && p.className==='active';}");
    assert(sb_script_realm_call(realm, "check", 5, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    failure(view, root, "pages/not-found.html", NULL, SB_SCRIPT_INVALID);
    assert(!strcmp(sb_view_title(view), "Good"));
    const struct {
        const char *name, *title;
    } invalid[] = {{"none", "Static"},     {"inline", "Inline"},   {"nodefer", "No defer"},
                   {"extra", "Extra"},     {"escape", "Escape"},   {"remote", "Remote"},
                   {"missing", "Missing"}, {"symlink", "Symlink"}, {"fragment", "Fragment"}};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        char entry[128];
        int n = snprintf(entry, sizeof entry, "pages/%s.html", invalid[i].name);
        assert(n > 0 && (size_t)n < sizeof entry);
        failure(view, root, entry, NULL, SB_SCRIPT_INVALID);
        assert(!strcmp(sb_view_title(view), invalid[i].title));
    }
    failure(view, root, "pages/multiple.html", NULL, SB_SCRIPT_SYNTAX);
    assert(!strcmp(sb_view_title(view), "Multiple"));
    realm = NULL;
    assert(sb_script_local_load(view, root, "pages/pair.html", 300, NULL, &realm, &result) ==
               SB_SCRIPT_OK &&
           realm);
    sb_script_result_dispose(&result);
    inspect(view,
            "function check(){return document.getElementById('note').textContent==='ordered';}");
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    const char *second_fail[] = {"pairsyntax", "pairthrow"};
    sb_script_status second_status[] = {SB_SCRIPT_SYNTAX, SB_SCRIPT_UNCAUGHT};
    for (size_t i = 0; i < 2; ++i) {
        char entry[64];
        int n = snprintf(entry, sizeof entry, "pages/%s.html", second_fail[i]);
        assert(n > 0 && (size_t)n < sizeof entry);
        realm = NULL;
        assert(sb_script_local_load(view, root, entry, 300, NULL, &realm, &result) ==
                   second_status[i] &&
               !realm && result.source_index == 1);
        sb_script_result_dispose(&result);
        inspect(view,
                "function check(){return document.getElementById('note').textContent==='Before';}");
    }
    failure(view, root, "pages/pairmissing.html", NULL, SB_SCRIPT_INVALID);
    inspect(view,
            "function check(){return document.getElementById('note').textContent==='Before';}");
    failure(view, root, "pages/pairescape.html", NULL, SB_SCRIPT_INVALID);
    inspect(view,
            "function check(){return document.getElementById('note').textContent==='Before';}");
    failure(view, root, "pages/badmarkup.html", NULL, SB_SCRIPT_INVALID);
    inspect(view,
            "function check(){return document.getElementById('note').textContent==='Before';}");
    realm = NULL;
    assert(sb_script_local_load(view, root, "pages/eight.html", 300, NULL, &realm, &result) ==
               SB_SCRIPT_OK &&
           realm);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    failure(view, root, "pages/nine.html", NULL, SB_SCRIPT_INVALID);
    sb_script_options pair_limit = sb_script_defaults();
    pair_limit.source_bytes = sizeof first_js + sizeof second_js - 2;
    realm = NULL;
    assert(sb_script_local_load(view, root, "pages/pair.html", 300, &pair_limit, &realm, &result) ==
               SB_SCRIPT_OK &&
           realm);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    --pair_limit.source_bytes;
    failure(view, root, "pages/pair.html", &pair_limit, SB_SCRIPT_INVALID);
    inspect(view,
            "function check(){return document.getElementById('note').textContent==='Before';}");
    failure(view, root, "pages/none.html", NULL, SB_SCRIPT_INVALID);
    assert(!strcmp(sb_view_title(view), "Static"));
    inspect(view,
            "function check(){return document.getElementById('note').textContent==='Static';}");
    failure(view, root, "pages/syntax.html", NULL, SB_SCRIPT_SYNTAX);
    assert(!strcmp(sb_view_title(view), "Syntax"));
    failure(view, root, "pages/throw.html", NULL, SB_SCRIPT_UNCAUGHT);
    assert(!strcmp(sb_view_title(view), "Throw"));
    failure(view, root, "pages/microthrow.html", NULL, SB_SCRIPT_UNCAUGHT);
    assert(!strcmp(sb_view_title(view), "Microthrow"));
    inspect(view,
            "function check(){return document.getElementById('note').textContent==='Before';}");
    sb_script_options opts = sb_script_defaults();
    opts.source_bytes = 0;
    failure(view, root, "pages/good.html", &opts, SB_SCRIPT_INVALID);
    assert(!strcmp(sb_view_title(view), "Good"));
    realm = NULL;
    assert(sb_script_local_load(view, root, "pages/empty.html", 300, &opts, &realm, &result) ==
               SB_SCRIPT_OK &&
           realm);
    assert(result.kind == SB_SCRIPT_UNDEFINED && !strcmp(sb_view_title(view), "Empty"));
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    opts.source_bytes = sizeof app_js - 1;
    realm = NULL;
    assert(sb_script_local_load(view, root, "pages/good.html", 300, &opts, &realm, &result) ==
               SB_SCRIPT_OK &&
           realm);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    opts.source_bytes = sizeof app_js - 2;
    failure(view, root, "pages/good.html", &opts, SB_SCRIPT_INVALID);
    assert(!strcmp(sb_view_title(view), "Good"));
    inspect(view,
            "function check(){return document.getElementById('note').textContent==='Before';}");
    poll_state state = {.view = view, .stop = 1};
    opts = sb_script_defaults();
    opts.cancelled = cancel_or_replace;
    opts.context = &state;
    failure(view, root, "pages/good.html", &opts, SB_SCRIPT_CANCELLED);
    assert(!strcmp(sb_view_title(view), "Good"));
    state.calls = 0;
    state.stop = 100;
    failure(view, root, "pages/loop.html", &opts, SB_SCRIPT_CANCELLED);
    assert(state.calls >= 100 && !strcmp(sb_view_title(view), "Loop"));
    state.calls = 0;
    state.replace = 1;
    failure(view, root, "pages/good.html", &opts, SB_SCRIPT_INVALID);
    assert(state.calls >= 1 && !strcmp(sb_view_title(view), "Replacement"));
    sb_view_destroy(view);
    local_close_root(root);
    const char *files[] = {"pages/good.html",       "pages/empty.html",   "pages/none.html",
                           "pages/inline.html",     "pages/nodefer.html", "pages/extra.html",
                           "pages/multiple.html",   "pages/escape.html",  "pages/remote.html",
                           "pages/missing.html",    "pages/symlink.html", "pages/syntax.html",
                           "pages/throw.html",      "pages/loop.html",    "pages/fragment.html",
                           "pages/microthrow.html", "scripts/my app.js",  "scripts/empty.js",
                           "scripts/microthrow.js", "scripts/bad.js",     "scripts/throw.js",
                           "scripts/loop.js",       "scripts/link.js"};
    const char *added[] = {"pages/pair.html",       "pages/pairsyntax.html",
                           "pages/pairthrow.html",  "pages/pairmissing.html",
                           "pages/pairescape.html", "pages/badmarkup.html",
                           "pages/eight.html",      "pages/nine.html",
                           "scripts/first.js",      "scripts/second.js"};
    for (size_t i = 0; i < sizeof added / sizeof added[0]; ++i) {
        path(full, sizeof full, root_path, added[i]);
        assert(!unlink(full));
    }
    for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
        path(full, sizeof full, root_path, files[i]);
        assert(!unlink(full));
    }
    path(full, sizeof full, root_path, "pages");
    assert(!rmdir(full));
    path(full, sizeof full, root_path, "scripts");
    assert(!rmdir(full));
    assert(!rmdir(root_path));
    puts("local deferred script tests passed");
    return 0;
}
