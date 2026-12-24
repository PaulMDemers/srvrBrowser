#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx,int size,const char *text){(void)ctx;return (sb_metrics){(int)strlen(text)*5,size,0};}
static void call(sb_script_realm *r,const char *name,sb_script_status expected,int truth){
    sb_script_result out={0};sb_script_status s=sb_script_realm_call(r,name,strlen(name),&out);
    if(s!=expected || (truth && (out.kind!=SB_SCRIPT_BOOLEAN || out.number!=1)))fprintf(stderr,"%s: %s (%s)\n",name,sb_script_status_name(s),out.message);
    assert(s==expected);if(truth)assert(out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
}
typedef struct { int armed; unsigned polls; } cancellation;
static int cancel_poll(void *context){cancellation *c=context;return c->armed && ++c->polls>=500;}
static void cancelled(void){
    char html[10000];size_t used=0;
    for(int i=0;i<80;++i){int n=snprintf(html+used,sizeof html-used,"<span class=hit></span>");assert(n>0 && (size_t)n<sizeof html-used);used+=(size_t)n;}
    const char script[]="let live=document.getElementsByClassName('hit');function work(){let a=Array.from(live);return a.length===80;}function intact(){return live.length===80;}";
    sb_view *v=sb_view_create(measure,NULL,NULL);assert(v && !sb_view_load_html(v,html,used) && !sb_view_layout(v,320));
    cancellation cancel={0};sb_script_options o=sb_script_defaults();o.cancelled=cancel_poll;o.context=&cancel;o.memory_bytes=262144;
    sb_script_realm *r=NULL;sb_script_result out={0};assert(sb_script_dom_create(v,script,strlen(script),&o,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    cancel.armed=1;call(r,"work",SB_SCRIPT_CANCELLED,0);cancel.armed=0;call(r,"intact",SB_SCRIPT_OK,1);call(r,"work",SB_SCRIPT_OK,1);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);sb_view_destroy(v);
}
static void standalone(void){
    const char script[]="let o={v:7};let a=[,undefined,o];let f=Array.from;let b=f(a);b.length===3 && b.indexOf(undefined)===0 && b[2]===o && b!==a && Array.isArray(b);";
    sb_script_result out={0};assert(sb_script_run(script,strlen(script),NULL,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
}
static void budget(void){
    const char html[]="<div></div>";const char script[]="let a=Array(4294967295);function work(){return Array.from(a);}function intact(){return a.length===4294967295;}";
    sb_view *v=sb_view_create(measure,NULL,NULL);assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,320));
    sb_script_options o=sb_script_defaults();o.steps=150;sb_script_realm *r=NULL;sb_script_result out={0};
    assert(sb_script_dom_create(v,script,strlen(script),&o,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    call(r,"work",SB_SCRIPT_LIMIT,0);call(r,"intact",SB_SCRIPT_OK,1);assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);sb_view_destroy(v);
}
int main(void){
    const char html[]="<div id=root><span id=a class='hit one' name=shared></span><span id=b class=hit name=shared></span><span id=c></span></div>";
    const char script[]="let root=document.getElementById('root');let a=document.getElementById('a');let b=document.getElementById('b');let c=document.getElementById('c');"
        "let live=document.getElementsByClassName('hit');let staticList=document.querySelectorAll('.hit');let saved;let f=Array.from;"
        "function initial(){saved=Array.from(live);let t=Array.from(a.classList);let child=f(root.children);let d=Array.from(document.children);"
        "let holes=Array.from([,undefined,7]);return Array.isArray(saved) && saved.length===2 && saved[0]===a && saved[1]===b && "
        "t.length===2 && t[0]==='hit' && t[1]==='one' && child.length===3 && child[2]===c && d[0]===document.documentElement && "
        "holes.length===3 && holes.indexOf(undefined)===0 && holes[2]===7 && Array.from([]).length===0 && Array.from(document.querySelectorAll('.none')).length===0 && Array.from(staticList,undefined)[1]===b && Array.from(document.getElementsByName('shared'))[1]===b && Array.from(root.getElementsByTagName('span'))[2]===c;}"
        "function stage(){a.className='one';c.className='hit';let x=Array.from(live);return x.length===2 && x[0]===b && x[1]===c && "
        "saved[0]===a && Array.from(a.classList).length===1 && Array.from(staticList)[0]===a;}"
        "function persisted(){let x=Array.from(live);return x.length===2 && x[0]===b && x[1]===c && saved[0]===a && Array.from(a.classList)[0]==='one';}"
        "function independent(){let x=Array.from(live);x[0]=a;x.length=1;return live.length===2 && saved.length===2 && Array.from(live)[0]===b;}"
        "function bad(){a.className='bad';Array.from(live,null);}function reject(){queueMicrotask(Array.from);}"
        "function map(x){return x;}function invalid(){try{Array.from();}catch(e){if(e.name!=='TypeError')return false;}"
        "try{Array.from(a.dataset);}catch(e){if(e.name!=='TypeError')return false;}"
        "try{Array.from(a);}catch(e){if(e.name!=='TypeError')return false;}"
        "if(Array.from(live,map)[1]!==b)return false;try{Array.from({},map);}catch(e){return e.name==='TypeError';}return false;}"
        "function removeFirst(v,i){if(i===0)v.className='one';return v;}"
        "function liveMap(){let x=Array.from(live,removeFirst);let ok=x.length===1 && x[0]===a && live.length===1 && live[0]===b;"
        "a.className='hit one';return ok && live.length===2;}"
        "function staticMap(){let x=Array.from(staticList,removeFirst);let ok=x.length===2 && x[0]===a && x[1]===b;"
        "a.className='hit one';return ok;}"
        "function removeToken(v,i){if(i===0)a.className='one';return v;}"
        "function tokenMap(){let x=Array.from(a.classList,removeToken);let ok=x.length===1 && x[0]==='hit';"
        "a.className='hit one';return ok;}"
        "function churn(){let i=0;while(i<400){let x=Array.from(live);i=i+1;}return saved[0]===a && saved[1]===b;}";
    sb_view *v=sb_view_create(measure,NULL,NULL);assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,320));
    sb_script_options o=sb_script_defaults();o.memory_bytes=131072;o.steps=1000000;sb_script_realm *r=NULL;sb_script_result out={0};
    sb_script_status created=sb_script_dom_create(v,script,strlen(script),&o,&r,&out);
    if(created!=SB_SCRIPT_OK)fprintf(stderr,"create: %s (%s) at %zu\n",sb_script_status_name(created),out.message,out.offset);
    assert(created==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    call(r,"initial",SB_SCRIPT_OK,1);call(r,"invalid",SB_SCRIPT_OK,1);call(r,"liveMap",SB_SCRIPT_OK,1);
    call(r,"staticMap",SB_SCRIPT_OK,1);call(r,"tokenMap",SB_SCRIPT_OK,1);call(r,"reject",SB_SCRIPT_TYPE,0);
    call(r,"stage",SB_SCRIPT_OK,1);assert(sb_script_dom_flush(r)==SB_SCRIPT_OK);call(r,"persisted",SB_SCRIPT_OK,1);
    call(r,"independent",SB_SCRIPT_OK,1);call(r,"bad",SB_SCRIPT_TYPE,0);call(r,"persisted",SB_SCRIPT_OK,1);call(r,"churn",SB_SCRIPT_OK,1);
    assert(!sb_view_load_html(v,"<p>new</p>",10));call(r,"persisted",SB_SCRIPT_INVALID,0);call(r,"liveMap",SB_SCRIPT_INVALID,0);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);sb_view_destroy(v);standalone();budget();cancelled();
    puts("Array.from indexed collections passed");return 0;
}
