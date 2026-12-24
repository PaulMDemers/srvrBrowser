#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void check(const char *source){
    sb_script_result r={0};sb_script_status s=sb_script_run(source,strlen(source),NULL,&r);
    if(s!=SB_SCRIPT_OK || r.kind!=SB_SCRIPT_BOOLEAN || r.number!=1)fprintf(stderr,"%s: %s (%s)\n",source,sb_script_status_name(s),r.message);
    assert(s==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
}
int main(void){
    check("let a=[];a.push()===0 && a.length===0 && a.pop()===undefined && a.length===0;");
    check("let a=[1];a.push(2,3)===3 && a.length===3 && a[1]===2 && a.pop()===3 && a.length===2;");
    check("let a=[1,2,,];a.pop()===undefined && a.length===2 && a.pop()===2 && a[1]===undefined;");
    check("let a=[];a['push'](5,6)===2 && a['pop']()===6 && a.length===1;");
    check("let a=[];let b=[];a.push===b.push && a.pop===b.pop && a.push!==a.pop;");
    check("let a=[];a.push=7;a.push===7 && a.length===0;");
    check("let a=[];let f=a.push;try{f(1);}catch(e){e.name==='TypeError';}");
    check("let a=[];let f=a.pop;try{f();}catch(e){e.name==='TypeError';}");
    check("let a=[];a.push(a);a.pop()===a && a.length===0;");
    check("let a=[1];a.push(a.pop(),2)===2 && a[0]===1 && a[1]===2;");
    check("let a=[];a.push({v:7});let x=a.pop();x.v===7 && a.length===0;");
    check("let a=[];a['push']=4;a.push===4 && a['push']===4;");
    check("let a=[];a[4294967294]=5;a.pop(9)===5 && a.length===4294967294;");
    check("let a=[1];a.foo=3;a.pop(1)===1 && a.foo===3 && a.length===0;");
    const char *stress="let a=[];let i=0;while(i<1000){a.push({x:i});a.pop();i=i+1;}a.length===0;";
    sb_script_options o=sb_script_defaults();o.memory_bytes=65536;sb_script_result r={0};
    assert(sb_script_run(stress,strlen(stress),&o,&r)==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
    const char *root="function make(){let i=0;while(i<400){let x=[i,{v:i}];i=i+1;}return 7;}let n=[1].push(make());n===2;";
    memset(&r,0,sizeof r);assert(sb_script_run(root,strlen(root),&o,&r)==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
    const char *budget="let a=[];function work(){let i=0;while(i<1000){a.push(i);i=i+1;}}function intact(){return a.length>=0;}";
    o=sb_script_defaults();o.steps=200;sb_script_realm *realm=NULL;memset(&r,0,sizeof r);
    assert(sb_script_realm_create(budget,strlen(budget),&o,&realm,&r)==SB_SCRIPT_OK);sb_script_result_dispose(&r);
    assert(sb_script_realm_call(realm,"work",4,&r)==SB_SCRIPT_LIMIT);sb_script_result_dispose(&r);
    assert(sb_script_realm_call(realm,"intact",6,&r)==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
    assert(sb_script_realm_destroy(realm)==SB_SCRIPT_OK);
    puts("array push and pop passed");return 0;
}
