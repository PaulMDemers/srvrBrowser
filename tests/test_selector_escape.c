#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) {
    (void)ctx; return (sb_metrics){(int)strlen(text)*5, size, 0};
}
static void check(sb_script_realm *realm, const char *name, sb_script_status expected) {
    sb_script_result result = {0};
    assert(sb_script_realm_call(realm, name, strlen(name), &result) == expected);
    if (expected == SB_SCRIPT_OK) assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
int main(void) {
    const char html[] = "<style>.card\\:wide .bar{width:208px}#a\\,b{height:21px}"
        ".\\31 23{padding:7px}.plain{border:3px solid black}"
        ".bad\\\n{height:99px}.plain{height:21px}"
        ".emoji\\1f600{margin:5px}#a\\,b.plain{min-width:9px}"
        ".q\\\"x{height:22px}/* \" */.plain{height:21px}"
        ".brace\\{x{max-width:12px}.-\\31 23{min-height:13px}"
        ".-é{max-height:14px}[data\\2d code='a\\3a b']{max-height:19px}</style>"
        "<div class='card card:wide'><div data-code='a:b' title='a,b' data-x='abCaBC' data-quote='a\"b' --x=ok id='a,b' class='bar 123 plain emoji😀 q\"x brace{x -123 -é --x'></div></div>"
        "<div id='tail�' class='bad�'></div>";
    sb_view *view = sb_view_create(measure, NULL, NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 320));
    sb_node *node = NULL;
    for (size_t i = 0; i < view->doc.count; ++i)
        if (!strcmp(view->doc.nodes[i].id, "a,b")) node = &view->doc.nodes[i];

    assert(node && node->style.width == 208 && node->style.height == 21 &&
           node->style.padding[0] == 7 && node->style.border == 3 &&
           node->style.margin[0] == 5 && node->style.min_width == 9 &&
           node->style.max_width == 12 && node->style.min_height == 13 &&
           node->style.max_height == 19);
    const char script[] =
        "let n=document.getElementById('a,b');"
        "function checks(){return document.querySelector('.card\\\\:wide .bar')===n && "
        "document.querySelector('#a\\\\,b')===n && n.matches('.\\\\31 23') && "
        "n.closest('.card\\\\:wide')!==null && n.matches('.plain') && "
        "n.matches('.emoji\\\\1f600') && n.matches(':is(#a\\\\,b,.none)') && "
        "n.matches('.-\\\\31 23') && n.matches('.-é') && n.matches('.brace\\\\{x');}"
        "function attrs(){return n.matches('[data\\\\2d code]') && "
        "n.matches('[data-code=a\\\\:b]') && n.matches('[data-code=\"a\\\\:b\"]') && "
        "n.matches('[title=\"a\\\\,b\"]') && n.matches('[data-x=\\\\61 bCaBC]') && "
        "n.matches('[data-x=\"a\\\\62 CaBC\"]') && "
        "n.matches('[data-x*=\"a\\\\42 Ca\" i]') && !n.matches('[data-x*=\"a\\\\42 Cz\" i]') && "
        "!n.matches('[data-x*=\"B\\\\43 a\" s]') && !n.matches('[data-code=missing]') && "
        "n.matches('[data-quote=\"a\\\\\\\"b\"]') && "
        "n.matches('[data-x=\"ab" "\\\\\\n" "CaBC\"]');}"
        "function bad(){return document.querySelector('.bad\\\\')===document.getElementById('tail�') && "
        "document.querySelector('#tail\\\\')===document.getElementById('tail�') && "
        "document.getElementById('tail�').matches('.bad\\\\') && "
        "document.querySelector('.other\\\\')===null;}"
        "function badNewline(){return document.querySelector('.bad" "\\\\\\n" "');}"
        "function badAttr(){return n.matches('[data-code=a" "\\\\\\n" "]');}"
        "function hyphenValid(){return n.matches('[--x]') && !n.matches('[-é]') && "
        "!n.matches('[-\\\\31]') && n.matches('.--x') && n.matches('.-é') && n.matches('.-\\\\31 23');}"
        "function badHyphenAttr(){return n.matches('[-]');}"
        "function badHyphenValue(){return n.matches('[data-x=-]');}"
        "function badHyphenPseudo(){return n.matches('.-:hover');}"
        "function badHyphen(){return document.querySelector('.-123');}";
    sb_script_realm *realm = NULL; sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    check(realm, "checks", SB_SCRIPT_OK); check(realm, "attrs", SB_SCRIPT_OK); check(realm, "bad", SB_SCRIPT_OK);
    check(realm, "badNewline", SB_SCRIPT_SYNTAX);
    check(realm, "badHyphen", SB_SCRIPT_SYNTAX); check(realm, "badAttr", SB_SCRIPT_SYNTAX);
    check(realm, "hyphenValid", SB_SCRIPT_OK); check(realm, "badHyphenAttr", SB_SCRIPT_SYNTAX);
    check(realm, "badHyphenValue", SB_SCRIPT_SYNTAX); check(realm, "badHyphenPseudo", SB_SCRIPT_SYNTAX);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(view); puts("selector escapes passed");
}
