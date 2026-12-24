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
    const char source[]="let a=Array(4294967295);a[4294967294]=7;function sparse(){let b=a.slice();return b.length===4294967295 && b[4294967294]===7;}"
        "function work(){let i=0;while(i<1000){let b=a.slice();i=i+1;}return true;}function intact(){return a[4294967294]===7;}";
    sb_script_options o=sb_script_defaults();o.steps=250;sb_script_realm *r=NULL;sb_script_result out={0};
    assert(sb_script_realm_create(source,strlen(source),&o,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"sparse",6,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"work",4,&out)==SB_SCRIPT_LIMIT);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"intact",6,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);
}
int main(void){
    check("let a=[1,2,3];let b=a.slice();Array.isArray(b) && b!==a && b.length===3 && b[0]===1 && b[2]===3;");
    check("let a=[1,2,3,4];let b=a.slice(-3,-1);b.length===2 && b[0]===2 && b[1]===3;");
    check("let a=[1,2,3];a.slice(-99,99).length===3 && a.slice(2,1).length===0 && a.slice(Infinity).length===0 && a.slice(-Infinity,1)[0]===1;");
    check("let a=[1,2,3];let b=a.slice('1',undefined);let c=a['slice'](null,2);b.length===2 && b[0]===2 && c.length===2 && c[1]===2;");
    check("let a=[,undefined,,3];let b=a.slice(0,3);b.length===3 && b.includes(undefined) && b.indexOf(undefined)===1;");
    check("let o={x:1};let a=[o,2];let b=a.slice();b[1]=7;o.x=9;a[1]===2 && b[0]===o && b[0].x===9;");
    check("let a=Array(4294967295);a[4294967294]=8;let b=a.slice(-2);b.length===2 && b[0]===undefined && b[1]===8;");
    check("let a=[1,2];a.foo=9;a['01']=4;let b=a.slice();b.length===2 && b.foo===undefined && b['01']===undefined;");
    check("let a=[1,2,3];a.slice(3/2,5/2)[0]===2 && a.slice(1,null).length===0 && a.slice(1,NaN).length===0;");
    check("let a=[];let f=a.slice;try{f();}catch(e){e.name==='TypeError';}");
    check("let a=[];a.slice=4;a.slice===4 && a['slice']===4;");
    const char *stress="let a=[{x:1},,3];let i=0;while(i<1000){let b=a.slice();i=i+1;}a[0].x===1;";
    sb_script_options o=sb_script_defaults();o.memory_bytes=65536;sb_script_result r={0};
    assert(sb_script_run(stress,strlen(stress),&o,&r)==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
    budget();puts("array slice passed");return 0;
}
