#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void check(const char *source){
    sb_script_result r={0};sb_script_status s=sb_script_run(source,strlen(source),NULL,&r);
    if(s!=SB_SCRIPT_OK || r.kind!=SB_SCRIPT_BOOLEAN || r.number!=1)fprintf(stderr,"%s: %s (%s)\n",source,sb_script_status_name(s),r.message);
    assert(s==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
}
static void budget(void){
    const char source[]="let a=Array(4294967295);function scan(){return a.indexOf('missing');}"
        "function includesHole(){return a.includes(undefined);}function intact(){return a.length===4294967295;}";
    sb_script_options o=sb_script_defaults();o.steps=150;sb_script_realm *r=NULL;sb_script_result out={0};
    assert(sb_script_realm_create(source,strlen(source),&o,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"scan",4,&out)==SB_SCRIPT_LIMIT);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"includesHole",12,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"intact",6,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);
}
int main(void){
    check("let a=[,undefined,NaN,0,'x'];a.includes(undefined) && a.indexOf(undefined)===1 && a.includes(NaN) && a.indexOf(NaN)===-1;");
    check("let a=Array(3);a.includes(undefined) && a.indexOf(undefined)===-1 && !a.includes(0);");
    check("let a=[,undefined];a.includes() && a.indexOf()===1;");
    check("let a=Array(4294967295);a[4294967294]=7;a.indexOf(7,-1)===4294967294 && a.includes(7,-1);");
    check("let a=[];!a.includes(1,{}) && a.indexOf(1,{})===-1;");
    check("let a=[1,2,1,3];a.indexOf(1)===0 && a.indexOf(1,1)===2 && a.indexOf(1,-2)===2 && a.indexOf(1,-99)===0;");
    check("let a=[1,2,1,3];a.includes(1,-2) && !a.includes(1,-1) && !a.includes(1,4) && a.indexOf(1,Infinity)===-1;");
    check("let a=[1,2,3];a.indexOf(2,3/2)===1 && a.indexOf(2,-3/2)===-1 && a.indexOf(1,NaN)===0 && a.indexOf(1,-Infinity)===0;");
    check("let a=[1,2,3];a.indexOf(2,'1')===1 && a.indexOf(2,true)===1 && a.indexOf(1,null)===0 && a.includes(1,undefined);");
    check("let o={};let a=[o];a.includes(o) && a.indexOf(o)===0 && !a.includes({}) && a.indexOf({})===-1;");
    check("let f=Array.isArray;let a=[f];a.includes(f) && a.indexOf(f)===0;");
    check("let a=[-0];a.includes(0) && a.indexOf(0)===0 && a['includes'](-0);");
    check("let a=['café'];a.includes('café') && a.indexOf('café')===0 && !a.includes('cafe');");
    check("let a=[];a.indexOf(1)===-1 && !a.includes(undefined) && a.includes===Array().includes;");
    check("let a=[];let f=a.includes;try{f(1);}catch(e){e.name==='TypeError';}");
    check("let a=[];a.includes=4;a.includes===4 && a['includes']===4;");
    budget();puts("array includes and indexOf passed");return 0;
}
