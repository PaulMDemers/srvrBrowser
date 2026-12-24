#include "core/internal.h"
#include <srvr_browser/script_dom.h>
#include <srvr_browser/srvrui.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define STYLE                                                                                                          \
    "<style>body{margin:0;background:white}.grid{display:grid;"                                                        \
    "grid-template-columns:40px 40px;grid-template-rows:10px;gap:4px;"                                                 \
    "width:84px;height:10px;background:#eeeeee}.item{display:block;width:20px;"                                        \
    "height:10px;background:#cc0000}.item.wide{width:40px;background:#008800}"                                         \
    ".item a{display:block;width:100%;height:10px;background:inherit}</style>"
static const char initial[] = STYLE "<div class=grid><div id=a name=shared class='item initial' true=wide false=initial><a href=first></a></div>"
                                    "<div id=b name=shared class='item initial' true=wide false=initial><a href=second></a></div></div><span id=label>old</span>";
static const char updated[] = STYLE "<div class=grid><div id=a name=shared class='item wide' true=wide false=initial><a href=first></a></div>"
                                    "<div id=b name=shared class='item wide' true=wide false=initial><a href=second></a></div></div><span id=label>42</span>";
static const char script_template[] =
    "let saved=document.querySelectorAll('.initial');let live=document.getElementsByName('shared');let label=document.getElementById('label');"
    "function initial(){return saved.length===2 && saved[0]===document.getElementById('a') && "
    "saved[1]===document.getElementById('b') && document.querySelectorAll('.wide').length===0 && label.textContent==='old';}"
    "function widen(){%s label.textContent=42;if(label.textContent!=='42')return false;"
    "label.textContent='4'.concat(2);let labelParts=[0,2];labelParts.fill(4,0,1);"
    "label.textContent=labelParts.join('');"
    "let q=document.querySelectorAll('.wide');return q.length===2 && q[0]===saved[0] && q[1]===saved[1] && "
    "document.querySelectorAll('.initial').length===0 && label.textContent==='42';}"
    "function wide(){let q=document.querySelectorAll('.wide');return saved.length===2 && "
    "q.length===2 && q[0]===saved[0] && q[1]===saved[1] && document.querySelectorAll('.initial').length===0 && label.textContent==='42';}"
    "function restore(){%s label.textContent=null;if(label.textContent!=='')return false;label.textContent='old';"
    "return saved.length===2 && document.querySelectorAll('.wide').length===0 && label.textContent==='old';}"
    "function failedCopy(){saved[0].className='item wide';return Array(4294967295).toSpliced();}"
    "function failedSplice(){saved[0].className='item wide';return Array(4294967294).splice(0,0,'x');}"
    "function failedFlat(){saved[0].className='item wide';let a=[];a[0]=a;return a.flat(Infinity);}"
    "function failedSort(){saved[0].className='item wide';return Array(4294967295).toSorted();}"
    "function failedMutatingSort(){saved[0].className='item wide';return Array(4294967295).sort();}"
    "function markWide(v){v.className='item wide';}function markInitial(v){v.className='item initial';}"
    "function failEach(v){v.className='item wide';throw 'failure';}"
    "function failedEach(){return Array.from(saved).forEach(failEach);}"
    "function wideName(v){return 'item wide';}function initialName(v){return 'item initial';}"
    "function failedMap(){return Array.from(saved).map(failEach);}"
    "function first(v,i){return i===0;}function second(v,i){return i===1;}"
    "function failedFilter(){return Array.from(saved).filter(failEach);}"
    "function failedSome(){return Array.from(saved).some(failEach);}"
    "function failedEvery(){return Array.from(saved).every(failEach);}"
    "function failedFind(){return Array.from(saved).find(failEach);}"
    "function failedFindIndex(){return Array.from(saved).findIndex(failEach);}"
    "function failedFindLast(){return Array.from(saved).findLast(failEach);}"
    "function failedFindLastIndex(){return Array.from(saved).findLastIndex(failEach);}"
    "function joinClass(a,v){return a+v;}"
    "function failReduce(a,v){saved[0].className='item wide';throw 'failure';}"
    "function failedReduce(){return [1].reduce(failReduce,'');}"
    "function failedReduceRight(){return [1].reduceRight(failReduce,'');}"
    "function widePair(v){return ['item ','wide'];}function initialPair(v){return ['item ','initial'];}"
    "function failedFlatMap(){return Array.from(saved).flatMap(failEach);}"
    "function hugeMapped(v){v.className='item wide';return Array(4294967295);}"
    "function failedFlatMapLimit(){return [saved[0]].flatMap(hugeMapped);}"
    "function failedFromMap(){return Array.from(saved,failEach);}"
    "function failedNodeList(){return saved.forEach(failEach);}"
    "function failedLiveNodeList(){return live.forEach(failEach);}";
static void call(sb_script_realm *realm, const char *name) {
    sb_script_result result = {0};
    sb_script_status status = sb_script_realm_call(realm, name, strlen(name), &result);
    if (status != SB_SCRIPT_OK)
        fprintf(stderr, "%s: %s (%s)\n", name, sb_script_status_name(status), result.message);
    assert(status == SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
}
static sb_view *page(const char *html) {
    sb_view *view = sb_srvrui_create(NULL);
    assert(view && !sb_view_load_html(view, html, strlen(html)) && !sb_view_layout(view, 100));
    return view;
}
static const sb_command *fill(sb_view *view, const char *id) {
    for (size_t n = 0; n < view->doc.count; ++n)
        if (!strcmp(view->doc.nodes[n].id, id))
            for (size_t i = 0; i < view->layout.count; ++i)
                if (view->layout.commands[i].node == n && view->layout.commands[i].op == SB_FILL)
                    return &view->layout.commands[i];
    assert(!"missing fill");
    return NULL;
}
static void compare(sb_view *view, sb_view *reference, int wide, int zoom, int density) {
    enum { WIDTH = 100, HEIGHT = 20, MAX_STRIDE = 403, MAX_ROWS = 80 };
    uint32_t actual[MAX_STRIDE * MAX_ROWS], expected[MAX_STRIDE * MAX_ROWS];
    int width = WIDTH * zoom, height = HEIGHT * zoom, stride = width * density + 3;
    assert(!sb_view_set_zoom(view, zoom * 100) && !sb_view_layout(view, width));
    assert(!sb_view_set_zoom(reference, zoom * 100) && !sb_view_layout(reference, width));
    bool found_text = false;
    for (size_t i = 0; i < view->layout.count; ++i) {
        const sb_command *command = &view->layout.commands[i];
        if (command->op == SB_TEXT && command->text && !strcmp(command->text, wide ? "42" : "old"))
            found_text = true;
    }
    assert(found_text);
    const sb_command *a = fill(view, "a"), *b = fill(view, "b");
    assert(a->x == 0 && b->x == 44 * zoom && a->y == 0 && b->y == 0);
    assert(a->w == (wide ? 40 : 20) * zoom && b->w == (wide ? 40 : 20) * zoom);
    assert(a->h == 10 * zoom && b->h == 10 * zoom);
    size_t count = (size_t)stride * height * density;
    assert(count <= sizeof actual / sizeof actual[0]);
    for (size_t i = 0; i < count; ++i)
        actual[i] = expected[i] = 0xaaaaaaaa;
    struct desk_canvas x, y;
    assert(!desk_canvas_init_scaled(&x, actual, width, height, stride, density));
    assert(!desk_canvas_init_scaled(&y, expected, width, height, stride, density));
    assert(!sb_srvrui_paint(view, &x, x.clip, 0) && !sb_srvrui_paint(reference, &y, y.clip, 0));
    assert(!memcmp(actual, expected, count * sizeof actual[0]));
    int scale = zoom * density;
    assert(actual[5 * scale * stride + 5 * scale] == (wide ? 0x008800 : 0xcc0000));
    assert(actual[5 * scale * stride + 30 * scale] == (wide ? 0x008800 : 0xeeeeee));
    assert(actual[5 * scale * stride + 74 * scale] == (wide ? 0x008800 : 0xeeeeee));
    assert(actual[5 * scale * stride + 42 * scale] == 0xeeeeee);
    size_t first = sb_view_link_at(view, 5 * zoom, 5 * zoom);
    size_t second = sb_view_link_at(view, 49 * zoom, 5 * zoom);
    assert(first && !strcmp(sb_view_link_href(view, first), "first"));
    assert(second && !strcmp(sb_view_link_href(view, second), "second"));
    assert((sb_view_link_at(view, 30 * zoom, 5 * zoom) == first) == !!wide);
    assert((sb_view_link_at(view, 74 * zoom, 5 * zoom) == second) == !!wide);
    assert(!sb_view_link_at(view, 42 * zoom, 5 * zoom));
}
static void all(sb_view *view, sb_view *reference, int wide) {
    for (int zoom = 1; zoom <= 2; ++zoom)
        for (int density = 1; density <= 2; ++density)
            compare(view, reference, wide, zoom, density);
}
static void run(const char *label, const char *widen, const char *restore) {
    char script[4096];
    int length = snprintf(script, sizeof script, script_template, widen, restore);
    assert(length > 0 && (size_t)length < sizeof script);
    sb_view *view = page(initial), *before = page(initial), *after = page(updated);
    sb_script_realm *realm = NULL;
    sb_script_result result = {0};
    assert(sb_script_dom_create(view, script, strlen(script), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    call(realm, "initial");
    all(view, before, 0);
    if (!strcmp(label, "array toSpliced") || !strcmp(label, "array splice") ||
        !strcmp(label, "array flat") || !strcmp(label, "array toSorted") ||
        !strcmp(label, "array sort") || !strcmp(label, "array forEach") ||
        !strcmp(label, "array map") || !strcmp(label, "array filter") ||
        !strcmp(label, "array some") || !strcmp(label, "array every") ||
        !strcmp(label, "array find") || !strcmp(label, "array findIndex") ||
        !strcmp(label, "array findLast") || !strcmp(label, "array findLastIndex") ||
        !strcmp(label, "array reduce") || !strcmp(label, "array reduceRight") ||
        !strcmp(label, "array flatMap") || !strcmp(label, "array from mapper") ||
        !strcmp(label, "nodelist forEach") || !strcmp(label, "live nodelist forEach")) {
        const char *name = !strcmp(label, "array toSpliced") ? "failedCopy" :
                           !strcmp(label, "array splice") ? "failedSplice" :
                           !strcmp(label, "array flat") ? "failedFlat" :
                           !strcmp(label, "array toSorted") ? "failedSort" :
                           !strcmp(label, "array sort") ? "failedMutatingSort" :
                           !strcmp(label, "array forEach") ? "failedEach" :
                           !strcmp(label, "array map") ? "failedMap" :
                           !strcmp(label, "array filter") ? "failedFilter" :
                           !strcmp(label, "array some") ? "failedSome" :
                           !strcmp(label, "array every") ? "failedEvery" :
                           !strcmp(label, "array find") ? "failedFind" :
                           !strcmp(label, "array findIndex") ? "failedFindIndex" :
                           !strcmp(label, "array findLast") ? "failedFindLast" :
                           !strcmp(label, "array findLastIndex") ? "failedFindLastIndex" :
                           !strcmp(label, "array reduce") ? "failedReduce" :
                           !strcmp(label, "array reduceRight") ? "failedReduceRight" :
                           !strcmp(label, "array flatMap") ? "failedFlatMap" :
                           !strcmp(label, "array from mapper") ? "failedFromMap" :
                           !strcmp(label, "nodelist forEach") ? "failedNodeList" : "failedLiveNodeList";
        sb_script_result failure = {0};
        sb_script_status expected = (!strcmp(label, "array forEach") || !strcmp(label, "array map") ||
                                     !strcmp(label, "array filter") || !strcmp(label, "array some") ||
                                     !strcmp(label, "array every") || !strcmp(label, "array find") ||
                                     !strcmp(label, "array findIndex") || !strcmp(label, "array findLast") ||
                                     !strcmp(label, "array findLastIndex") || !strcmp(label, "array reduce") ||
                                     !strcmp(label, "array reduceRight") || !strcmp(label, "array flatMap") ||
                                     !strcmp(label, "array from mapper") || !strcmp(label, "nodelist forEach") ||
                                     !strcmp(label, "live nodelist forEach")) ?
                                    SB_SCRIPT_UNCAUGHT : SB_SCRIPT_LIMIT;
        assert(sb_script_realm_call(realm, name, strlen(name), &failure) == expected);
        sb_script_result_dispose(&failure);
        call(realm, "initial");
        all(view, before, 0);
    }
    if (!strcmp(label, "array flatMap")) {
        sb_script_result failure = {0};
        assert(sb_script_realm_call(realm, "failedFlatMapLimit", 18, &failure) == SB_SCRIPT_LIMIT);
        sb_script_result_dispose(&failure);
        call(realm, "initial");
        all(view, before, 0);
    }
    call(realm, "widen");
    all(view, before, 0);
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "wide");
    all(view, after, 1);
    call(realm, "restore");
    all(view, after, 1);
    size_t limit = view->limits.commands;
    view->limits.commands = 1;
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_LIMIT);
    view->limits.commands = limit;
    call(realm, "wide");
    all(view, after, 1);
    call(realm, "restore");
    assert(sb_script_dom_flush(realm) == SB_SCRIPT_OK);
    call(realm, "initial");
    all(view, before, 0);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
    sb_view_destroy(after);
    sb_view_destroy(before);
    sb_view_destroy(view);
    printf("%s class grid mutation and rollback passed\n", label);
}

int main(void) {
    run("split", "let p='item wide'.split(' ');saved[0].className=p[0]+' '+p[1];saved[1].className=p[0]+' '+p[1];",
        "let p='item initial'.split(' ');saved[0].className=p[0]+' '+p[1];saved[1].className=p[0]+' '+p[1];");
    run("trim", "let n='  item wide  '.trim();saved[0].className=n;saved[1].className=n;",
        "let n='  item initial  '.trim();saved[0].className=n;saved[1].className=n;");
    run("replace", "saved[0].className=saved[0].className.replace('initial','wide');"
                   "saved[1].className=saved[1].className.replaceAll('initial','wide');",
        "saved[0].className=saved[0].className.replace('wide','initial');"
        "saved[1].className=saved[1].className.replaceAll('wide','initial');");
    run("string index", "let s='wi';let n='item '+s[0]+s['1']+'de';"
                        "saved[0].className=n;saved[1].className=n;",
        "let s='initial';let n='item '+s[0]+s.slice(1,s['length']);"
        "saved[0].className=n;saved[1].className=n;");
    run("attribute coercion", "saved[0].className='item '+saved[0].getAttribute(true);"
                              "saved[1].className='item '+saved[1].getAttribute(true);",
        "saved[0].className='item '+saved[0].getAttribute(false);"
        "saved[1].className='item '+saved[1].getAttribute(false);");
    run("class primitive", "saved[0].className=true;saved[1].className=true;"
                           "if(saved[0].className!=='true')return false;"
                           "saved[0].classList.add('item','wide');saved[1].classList.add('item','wide');",
        "saved[0].classList.value=null;saved[1].classList.value=null;"
        "if(saved[0].className!=='null')return false;"
        "saved[0].classList.add('item','initial');saved[1].classList.add('item','initial');");
    run("computed classList value", "let key='value';saved[0].classList[key]='item wide';"
                                    "saved[1].classList[key]='item wide';"
                                    "if(saved[0].classList['length']!==2)return false;",
        "let key='value';saved[0].classList[key]='item initial';saved[1].classList[key]='item initial';");
    run("token primitive", "saved[0].classList.remove('initial');saved[1].classList.remove('initial');"
                           "saved[0].classList.add(true,'item','wide');saved[1].classList.add(true,'item','wide');",
        "saved[0].classList.remove('wide');saved[1].classList.remove('wide');"
        "saved[0].classList.add(null,'item','initial');saved[1].classList.add(null,'item','initial');");
    run("string padding", "saved[0].className='wide'.padStart(9,'item ');"
                          "saved[1].className='item'.padEnd(9,' wide');",
        "saved[0].className='initial'.padStart(12,'item ');"
        "saved[1].className='item'.padEnd(12,' initial');");
    run("string concat", "saved[0].className='item'.concat(' ','wide');"
                         "saved[1].className='item'.concat(' ','wide');",
        "saved[0].className='item'.concat(' ','initial');"
        "saved[1].className='item'.concat(' ','initial');");
    run("string repeat", "let n='item'+' '.repeat(2)+'wide';"
                         "saved[0].className=n;saved[1].className=n;",
        "let n='item'+' '.repeat(2)+'initial';"
        "saved[0].className=n;saved[1].className=n;");
    run("well-formed string", "let raw='item wide\\ud800';if(raw.isWellFormed())return false;"
                              "let n=raw.toWellFormed().replace('\\ufffd','');"
                              "saved[0].className=n;saved[1].className=n;",
        "let raw='item initial\\udc00';let n=raw.toWellFormed().replace('\\ufffd','');"
        "saved[0].className=n;saved[1].className=n;");
    run("array fill", "let p=Array(2);p.fill('wide');"
                      "saved[0].className='item '+p[0];saved[1].className='item '+p[1];",
        "let p=Array(2);p.fill('initial');"
        "saved[0].className='item '+p[0];saved[1].className='item '+p[1];");
    run("array toReversed", "let n=['wide','item'].toReversed().join(' ');"
                            "saved[0].className=n;saved[1].className=n;",
        "let n=['initial','item'].toReversed().join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("array with", "let n=['item','old'].with(1,'wide').join(' ');"
                      "saved[0].className=n;saved[1].className=n;",
        "let n=['item','old'].with(-1,'initial').join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("array copyWithin", "let a=['item','wide','old'];a.copyWithin(2,1,2);let n=a[0]+' '+a[2];"
                            "saved[0].className=n;saved[1].className=n;",
        "let a=['item','initial','old'];a.copyWithin(2,1,2);let n=a[0]+' '+a[2];"
        "saved[0].className=n;saved[1].className=n;");
    run("array shift", "let a=['discard','item','wide'];a.shift();let n=a.join(' ');"
                       "saved[0].className=n;saved[1].className=n;",
        "let a=['discard','item','initial'];a.shift();let n=a.join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("array unshift", "let a=['wide'];a.unshift('item');let n=a.join(' ');"
                         "saved[0].className=n;saved[1].className=n;",
        "let a=['initial'];a.unshift('item');let n=a.join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("array toSpliced", "let n=['item','old'].toSpliced(1,1,'wide').join(' ');"
                           "saved[0].className=n;saved[1].className=n;",
        "let n=['item','old'].toSpliced(1,1,'initial').join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("array splice", "let a=['item','old'];let r=a.splice(1,1,'wide');if(r[0]!=='old')return false;"
                        "let n=a.join(' ');saved[0].className=n;saved[1].className=n;",
        "let a=['item','old'];a.splice(1,1,'initial');let n=a.join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("array flat", "let n=[['item'],['wide']].flat().join(' ');"
                      "saved[0].className=n;saved[1].className=n;",
        "let n=[['item'],['initial']].flat().join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("array toSorted", "let n=['wide','item'].toSorted().join(' ');"
                          "saved[0].className=n;saved[1].className=n;",
        "let n=['item','initial'].toSorted().join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("array sort", "let a=['wide','item'];a.sort();let n=a.join(' ');"
                      "saved[0].className=n;saved[1].className=n;",
        "let a=['item','initial'];a.sort();let n=a.join(' ');"
        "saved[0].className=n;saved[1].className=n;");
    run("string substr", "let n='xxitem wideyy'.substr(2,9);"
                         "saved[0].className=n;saved[1].className=n;",
        "let n='xxitem initialyy'.substr(2,12);"
        "saved[0].className=n;saved[1].className=n;");
    run("array forEach", "Array.from(saved).forEach(markWide);",
        "Array.from(saved).forEach(markInitial);");
    run("array map", "let n=Array.from(saved).map(wideName);"
                     "saved[0].className=n[0];saved[1].className=n[1];",
        "let n=Array.from(saved).map(initialName);"
        "saved[0].className=n[0];saved[1].className=n[1];");
    run("array filter", "let a=Array.from(saved);a.filter(first)[0].className='item wide';"
                        "a.filter(second)[0].className='item wide';",
        "let a=Array.from(saved);a.filter(first)[0].className='item initial';"
        "a.filter(second)[0].className='item initial';");
    run("array some", "if(!Array.from(saved).some(first))return false;"
                      "saved[0].className='item wide';saved[1].className='item wide';",
        "if(!Array.from(saved).some(second))return false;"
        "saved[0].className='item initial';saved[1].className='item initial';");
    run("array every", "if(Array.from(saved).every(first))return false;"
                       "saved[0].className='item wide';saved[1].className='item wide';",
        "if(Array.from(saved).every(second))return false;"
        "saved[0].className='item initial';saved[1].className='item initial';");
    run("array find", "let a=Array.from(saved);a.find(first).className='item wide';"
                      "a.find(second).className='item wide';",
        "let a=Array.from(saved);a.find(first).className='item initial';"
        "a.find(second).className='item initial';");
    run("array findIndex", "let a=Array.from(saved);a[a.findIndex(first)].className='item wide';"
                           "a[a.findIndex(second)].className='item wide';",
        "let a=Array.from(saved);a[a.findIndex(first)].className='item initial';"
        "a[a.findIndex(second)].className='item initial';");
    run("array findLast", "let a=Array.from(saved);a.findLast(first).className='item wide';"
                          "a.findLast(second).className='item wide';",
        "let a=Array.from(saved);a.findLast(first).className='item initial';"
        "a.findLast(second).className='item initial';");
    run("array findLastIndex", "let a=Array.from(saved);a[a.findLastIndex(first)].className='item wide';"
                               "a[a.findLastIndex(second)].className='item wide';",
        "let a=Array.from(saved);a[a.findLastIndex(first)].className='item initial';"
        "a[a.findLastIndex(second)].className='item initial';");
    run("array reduce", "let n=['item ','wide'].reduce(joinClass,'');"
                        "saved[0].className=n;saved[1].className=n;",
        "let n=['item ','initial'].reduce(joinClass,'');"
        "saved[0].className=n;saved[1].className=n;");
    run("array reduceRight", "let n=['wide','item '].reduceRight(joinClass,'');"
                             "saved[0].className=n;saved[1].className=n;",
        "let n=['initial','item '].reduceRight(joinClass,'');"
        "saved[0].className=n;saved[1].className=n;");
    run("array flatMap", "let n=Array.from(saved).flatMap(widePair);"
                         "saved[0].className=n[0]+n[1];saved[1].className=n[2]+n[3];",
        "let n=Array.from(saved).flatMap(initialPair);"
        "saved[0].className=n[0]+n[1];saved[1].className=n[2]+n[3];");
    run("array from mapper", "let n=Array.from(saved,wideName);"
                             "saved[0].className=n[0];saved[1].className=n[1];",
        "let n=Array.from(saved,initialName);"
        "saved[0].className=n[0];saved[1].className=n[1];");
    run("nodelist forEach", "saved.forEach(markWide);", "saved['forEach'](markInitial);");
    run("live nodelist forEach", "live.forEach(markWide);", "live['forEach'](markInitial);");
    run("array lastIndexOf", "let p=['item','wide','wide'];let i=p.lastIndexOf('wide');"
                             "saved[0].className=p[0]+' '+p[i];saved[1].className=p[0]+' '+p[i];",
        "let p=['item','initial','initial'];let i=p.lastIndexOf('initial');"
        "saved[0].className=p[0]+' '+p[i];saved[1].className=p[0]+' '+p[i];");
    return 0;
}
