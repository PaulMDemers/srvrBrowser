#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx,int size,const char *text) {(void)ctx;return (sb_metrics){(int)strlen(text)*5,size,0};}
int main(void) {
    const char html[]="<div id=a data-x=y class=test></div>";
    const char script[]="let a=document.getElementById('a');let list=document.querySelectorAll('div');"
        "function check(){return Array.isArray([]) && !Array.isArray(document) && !Array.isArray(a) && "
        "!Array.isArray(a.dataset) && !Array.isArray(a.classList) && !Array.isArray(a.children) && !Array.isArray(list);}";
    sb_view *v=sb_view_create(measure,NULL,NULL);assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,320));
    sb_script_realm *r=NULL;sb_script_result out={0};assert(sb_script_dom_create(v,script,strlen(script),NULL,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"check",5,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);
    sb_script_result_dispose(&out);assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);sb_view_destroy(v);puts("array host distinction passed");return 0;
}
