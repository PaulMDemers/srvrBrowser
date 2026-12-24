#include <srvr_browser/script.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void check(const char *source) {
    sb_script_result result={0}; sb_script_status status=sb_script_run(source,strlen(source),NULL,&result);
    if(status!=SB_SCRIPT_OK || result.kind!=SB_SCRIPT_BOOLEAN || result.number!=1)
        fprintf(stderr,"%s: %s (%s), kind=%d value=%g\n",source,sb_script_status_name(status),result.message,result.kind,result.number);
    assert(status==SB_SCRIPT_OK && result.kind==SB_SCRIPT_BOOLEAN && result.number==1); sb_script_result_dispose(&result);
}
int main(void) {
    check("Array.isArray([]) && Array.isArray([1]) && !Array.isArray({}) && !Array.isArray(0) && !Array.isArray(null) && !Array.isArray();");
    check("let f=Array.isArray;f([]) && !f({}) && typeof Array===\"function\" && Array.isArray===Array.isArray;");
    check("function f(Array){return Array;} f(7)===7 && Array.isArray([]);");
    check("let Array=3; Array===3;");
    check("let a=[];a.length===0 && a[0]===undefined;");
    check("let a=[2,3];a.length===2 && a[0]===2 && a[1]===3 && a[2]===undefined;");
    check("let a=[,4,,];a.length===3 && a[0]===undefined && a[1]===4 && a[2]===undefined;");
    check("let a=[1,2,];a.length===2 && a[1]===2;");
    check("let a=[1];let b=a;b[3]=7;a.length===4 && a[2]===undefined && a[3]===7;");
    check("let a=[1,2,3];a.length=1;a.length===1 && a[0]===1 && a[1]===undefined && a[2]===undefined;");
    check("let a=[1];a.length=5;a.length===5 && a[4]===undefined && a[0]===1;");
    check("let a=[];a['01']=8;a['4294967295']=7;a.length===0 && a['01']===8 && a['4294967295']===7;");
    check("let a=[];a[4294967294]=5;a.length===4294967295 && a[4294967294]===5;");
    check("let o={length:4};o[9]=7;o.length===4 && o[9]===7;");
    check("let a=[[1],[],[2,3]];a[0][0]===1 && a[1].length===0 && a[2][1]===3;");
    check("let a=[1,2,3];a['length']='2';a.length===2 && a[2]===undefined;");
    check("let a=[1,2];a.foo=8;a.length=0;a.foo===8 && a[0]===undefined;");
    check("let a=[];a[0]=a;a[0]===a && a.length===1;");
    check("let a=[1,2];a[0]++;a[1]+=3;a[0]===2 && a[1]===5 && a.length===2;");
    check("let a=[1];let i=0;while(i<300){let t=[i,{x:i}];i=i+1;}a[0]===1;");
    const char *bad[] = {"let a=[1 2];", "let a=[1;", "let a=[1,,2;"};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];++i) {
        sb_script_result r={0}; assert(sb_script_run(bad[i],strlen(bad[i]),NULL,&r)==SB_SCRIPT_SYNTAX); sb_script_result_dispose(&r);
    }
    const char *stress="let a=[];a[0]=a;let i=0;while(i<2000){let t=[i,{x:i}];i=i+1;}a[0]===a;";
    sb_script_options options=sb_script_defaults(); options.memory_bytes=65536;
    sb_script_result result={0}; sb_script_status status=sb_script_run(stress,strlen(stress),&options,&result);
    assert(status==SB_SCRIPT_OK && result.kind==SB_SCRIPT_BOOLEAN && result.number==1); sb_script_result_dispose(&result);
    puts("array literals passed");return 0;
}
