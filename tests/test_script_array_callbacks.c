#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx,int size,const char *text){(void)ctx;return (sb_metrics){(int)strlen(text)*5,size,0};}
static void call(sb_script_realm *r,const char *name,sb_script_status expected,int boolean,int value){
    sb_script_result out={0}; sb_script_status status=sb_script_realm_call(r,name,strlen(name),&out);
    if(status!=expected) fprintf(stderr,"%s: %s (%s)\n",name,sb_script_status_name(status),out.message);
    assert(status==expected); if(boolean) assert(out.kind==SB_SCRIPT_BOOLEAN && out.number==value); sb_script_result_dispose(&out);
}
int main(void){
    const char html[]="<p id=a>text</p>";
    const char script[]="let isArray=Array.isArray;let ctor=Array;let push=[].push;let a=document.getElementById('a');"
        "function micro(){queueMicrotask(isArray);}function microPush(){queueMicrotask(push);}function microCtor(){queueMicrotask(ctor);}function timer(){setTimeout(isArray,0);}"
        "function listen(){a.addEventListener('click',isArray);}function unlisten(){a.removeEventListener('click',isArray);}"
        "function intact(){return isArray([]) && !isArray(a);}";
    sb_view *v=sb_view_create(measure,NULL,NULL);assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,320));
    sb_script_realm *r=NULL;sb_script_result out={0};assert(sb_script_dom_create(v,script,strlen(script),NULL,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    call(r,"isArray",SB_SCRIPT_OK,1,0);assert(sb_script_realm_call(r,"ctor",4,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_OBJECT);sb_script_result_dispose(&out);call(r,"push",SB_SCRIPT_TYPE,0,0);
    call(r,"micro",SB_SCRIPT_TYPE,0,0);call(r,"microPush",SB_SCRIPT_TYPE,0,0);call(r,"microCtor",SB_SCRIPT_TYPE,0,0);call(r,"timer",SB_SCRIPT_TYPE,0,0);
    call(r,"listen",SB_SCRIPT_TYPE,0,0);call(r,"unlisten",SB_SCRIPT_TYPE,0,0);call(r,"intact",SB_SCRIPT_OK,1,1);
    assert(sb_script_dom_checkpoint(r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);int fired=-1;
    assert(sb_script_dom_pump(r,0,&fired,&out)==SB_SCRIPT_OK && fired==0);sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);sb_view_destroy(v);puts("intrinsic callback boundaries passed");return 0;
}
