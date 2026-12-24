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
static int cancel_poll(void *context){cancellation *c=context;return c->armed && ++c->polls>=250;}
static void limits(void){
    char html[16000];size_t used=(size_t)snprintf(html,sizeof html,"<div id=a");
    for(int i=0;i<180;++i){int n=snprintf(html+used,sizeof html-used," data-x%d='v'",i);assert(n>0 && (size_t)n<sizeof html-used);used+=(size_t)n;}
    int n=snprintf(html+used,sizeof html-used,"></div>");assert(n>0);used+=(size_t)n;
    const char script[]="let a=document.getElementById('a');function work(){return a.getAttributeNames().length===181;}function intact(){return a.getAttribute('id')==='a';}";
    sb_view *v=sb_view_create(measure,NULL,NULL);assert(v && !sb_view_load_html(v,html,used) && !sb_view_layout(v,320));
    sb_script_options opt=sb_script_defaults();opt.steps=150;sb_script_realm *r=NULL;sb_script_result out={0};
    assert(sb_script_dom_create(v,script,strlen(script),&opt,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    call(r,"work",SB_SCRIPT_LIMIT,0);call(r,"intact",SB_SCRIPT_OK,1);assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);
    cancellation cancel={0};opt=sb_script_defaults();opt.memory_bytes=262144;opt.cancelled=cancel_poll;opt.context=&cancel;
    r=NULL;assert(sb_script_dom_create(v,script,strlen(script),&opt,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    cancel.armed=1;call(r,"work",SB_SCRIPT_CANCELLED,0);cancel.armed=0;call(r,"intact",SB_SCRIPT_OK,1);
    call(r,"work",SB_SCRIPT_OK,1);assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);sb_view_destroy(v);
}
static void xml(void){
    const char html[]="<html xmlns='http://www.w3.org/1999/xhtml'><head><title>x</title></head><body><div id='a' CLASS='upper' class='x' Data-Z='y'/></body></html>";
    const char script[]="let a=document.getElementById('a');function check(){let n=a.getAttributeNames();return n.length===4 && n[0]==='id' && n[1]==='CLASS' && n[2]==='class' && n[3]==='Data-Z';}";
    sb_view *v=sb_view_create(measure,NULL,NULL);assert(v && !sb_view_load_xhtml(v,html,strlen(html)) && !sb_view_layout(v,320));
    sb_script_realm *r=NULL;sb_script_result out={0};assert(sb_script_dom_create(v,script,strlen(script),NULL,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    call(r,"check",SB_SCRIPT_OK,1);assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);sb_view_destroy(v);
}
int main(void){
    const char html[]="<div id=a class=x data-v=z title=t TITLE=duplicate></div><div id=b title=t></div><i></i>";
    const char script[]="let a=document.getElementById('a');let b=document.getElementById('b');let empty=document.querySelector('i');let saved;"
        "function initial(){saved=a.getAttributeNames();let n=a.getAttributeNames();return empty.getAttributeNames().length===0 && Array.isArray(n) && n!==saved && n.length===4 && n[0]==='id' && n[1]==='class' && n[2]==='data-v' && n[3]==='title';}"
        "function unchanged(){a.className='x';let n=a.getAttributeNames();return n[1]==='class' && n[2]==='data-v';}"
        "function stage(){a.removeAttribute('class');let gone=a.getAttributeNames();a.className='x';let n=a.getAttributeNames();"
        "b.classList.add('new');let m=b.getAttributeNames();return gone.length===3 && gone[1]==='data-v' && n.length===4 && n[1]==='data-v' && n[2]==='title' && n[3]==='class' && "
        "m.length===3 && m[0]==='id' && m[1]==='title' && m[2]==='class' && saved[1]==='class';}"
        "function after(){let n=a.getAttributeNames();let m=b.getAttributeNames();return n.length===4 && n[1]==='data-v' && n[3]==='class' && m[2]==='class' && saved[1]==='class';}"
        "function bad(){a.removeAttribute('class');a.setAttribute('href','bad');}"
        "function removeSeparate(){a.removeAttribute('class');return a.getAttributeNames().length===3;}"
        "function addSeparate(){a.setAttribute('class','x');return after();}"
        "function independent(){let n=a.getAttributeNames();n[0]='changed';n.length=1;return a.getAttributeNames()[0]==='id' && saved.length===4 && saved[0]==='id';}"
        "function restoreAbsent(){b.removeAttribute('class');let n=b.getAttributeNames();return n.length===2 && n[1]==='title';}"
        "function missingReceiver(){let f=a.getAttributeNames;try{f();}catch(e){return e.name==='TypeError';}return false;}"
        "function churn(){let i=0;while(i<80){let n=a.getAttributeNames();i=i+1;}return saved[1]==='class';}";
    sb_view *v=sb_view_create(measure,NULL,NULL);assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,320));
    sb_script_options options=sb_script_defaults();options.memory_bytes=262144;
    sb_script_realm *r=NULL;sb_script_result out={0};assert(sb_script_dom_create(v,script,strlen(script),&options,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    call(r,"initial",SB_SCRIPT_OK,1);call(r,"missingReceiver",SB_SCRIPT_OK,1);call(r,"unchanged",SB_SCRIPT_OK,1);
    assert(sb_script_dom_flush(r)==SB_SCRIPT_OK);call(r,"initial",SB_SCRIPT_OK,1);call(r,"stage",SB_SCRIPT_OK,1);assert(sb_script_dom_flush(r)==SB_SCRIPT_OK);
    call(r,"after",SB_SCRIPT_OK,1);call(r,"bad",SB_SCRIPT_TYPE,0);call(r,"after",SB_SCRIPT_OK,1);call(r,"removeSeparate",SB_SCRIPT_OK,1);assert(sb_script_dom_flush(r)==SB_SCRIPT_OK);
    call(r,"addSeparate",SB_SCRIPT_OK,1);assert(sb_script_dom_flush(r)==SB_SCRIPT_OK);call(r,"after",SB_SCRIPT_OK,1);call(r,"independent",SB_SCRIPT_OK,1);call(r,"churn",SB_SCRIPT_OK,1);call(r,"restoreAbsent",SB_SCRIPT_OK,1);
    assert(sb_script_dom_flush(r)==SB_SCRIPT_OK);assert(!sb_view_load_html(v,"<p>new</p>",10));call(r,"after",SB_SCRIPT_INVALID,0);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);sb_view_destroy(v);xml();limits();puts("attribute name snapshots passed");return 0;
}
