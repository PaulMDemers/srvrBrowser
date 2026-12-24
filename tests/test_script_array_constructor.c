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
    char source[8000];size_t used=(size_t)snprintf(source,sizeof source,"function work(){return Array(");
    for(int i=0;i<250;++i){int n=snprintf(source+used,sizeof source-used,"%s%d",i?",":"",i);assert(n>0 && (size_t)n<sizeof source-used);used+=(size_t)n;}
    int n=snprintf(source+used,sizeof source-used,");}function intact(){return true;}");assert(n>0 && (size_t)n<sizeof source-used);used+=(size_t)n;
    sb_script_options options=sb_script_defaults();options.steps=150;sb_script_realm *r=NULL;sb_script_result out={0};
    assert(sb_script_realm_create(source,used,&options,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"work",4,&out)==SB_SCRIPT_LIMIT);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"intact",6,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);
}
int main(void){
    check("let a=Array();Array.isArray(a) && a.length===0;");
    check("let a=Array(3);a.length===3 && a[0]===undefined && a[2]===undefined;");
    check("let a=Array(-0);a.length===0 && Array.isArray(a);");
    check("let x={v:7};let a=Array(x);a.length===1 && a[0]===x && a[0].v===7;");
    check("let a=Array(true);a.length===1 && a[0]===true;");
    check("let a=Array(4294967295);a.length===4294967295 && a[4294967294]===undefined;");
    check("let a=Array(1,2,3);a.length===3 && a[0]===1 && a[1]===2 && a[2]===3;");
    check("let a=Array('3');a.length===1 && a[0]==='3';");
    check("let a=Array(undefined);let b=Array(null);a.length===1 && a[0]===undefined && b.length===1 && b[0]===null;");
    check("let f=Array;let a=f(2);let b=f(1,2);a.length===2 && b[1]===2 && Array.isArray(a);");
    check("function f(Array){return Array;}f(7)===7 && Array.isArray(Array());");
    check("let Array=4;Array===4;");
    check("let f=Array;{let Array=7;}let a=f('x');a.length===1 && a[0]==='x';");
    check("try{Array(-1);}catch(e){e.name==='TypeError';}");
    check("let a=Array(2);a.push(3)===3 && a.pop()===3 && a.length===2;");
    const char *bad[]={"Array(-1);","Array(3/2);","Array(NaN);","Array(Infinity);","Array(4294967296);"};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];++i){sb_script_result r={0};assert(sb_script_run(bad[i],strlen(bad[i]),NULL,&r)==SB_SCRIPT_TYPE);sb_script_result_dispose(&r);}
    const char *stress="let a=Array(4294967295);a[2]=a;let i=0;while(i<800){let x=Array(i,{v:i});i=i+1;}a[2]===a && a.length===4294967295;";
    sb_script_options o=sb_script_defaults();o.memory_bytes=65536;sb_script_result r={0};
    assert(sb_script_run(stress,strlen(stress),&o,&r)==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
    const char *roots="function make(){let i=0;while(i<400){let x=Array(i,{v:i});i=i+1;}return 7;}let a=Array({v:1},make());a[0].v===1 && a[1]===7;";
    memset(&r,0,sizeof r);assert(sb_script_run(roots,strlen(roots),&o,&r)==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
    budget();puts("array constructor passed");return 0;
}
