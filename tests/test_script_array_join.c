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
    const char source[]="let a=Array(4294967295);function work(){return a.join();}function intact(){return a.length===4294967295;}";
    sb_script_options o=sb_script_defaults();o.steps=150;sb_script_realm *r=NULL;sb_script_result out={0};
    assert(sb_script_realm_create(source,strlen(source),&o,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"work",4,&out)==SB_SCRIPT_LIMIT);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"intact",6,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);
    const char memory_source[]="let a=Array(4096);function work(){return a.join('0123456789abcdef');}function intact(){return a.length===4096;}";
    o=sb_script_defaults();o.memory_bytes=16384;r=NULL;
    assert(sb_script_realm_create(memory_source,strlen(memory_source),&o,&r,&out)==SB_SCRIPT_OK);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"work",4,&out)==SB_SCRIPT_LIMIT);sb_script_result_dispose(&out);
    assert(sb_script_realm_call(r,"intact",6,&out)==SB_SCRIPT_OK && out.kind==SB_SCRIPT_BOOLEAN && out.number==1);sb_script_result_dispose(&out);
    assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK);
}
int main(void){
    check("let a=[];a.join()==='' && a.join(':')==='';");
    check("let a=['a',null,undefined,,4];a.join()==='a,,,,4' && a.join('|')==='a||||4';");
    check("let a=[1,true,false,NaN,Infinity];a.join(':')==='1:true:false:NaN:Infinity';");
    check("let a=Array(3);a.join()===',,' && a.join('')==='';");
    check("let a=['a','b'];a.join(undefined)==='a,b' && a.join(null)==='anullb' && a.join(0)==='a0b' && a['join']('')==='ab';");
    check("let a=['café','🌙'];a.join('!')==='café!🌙' && a.join('!').length===7;");
    check("let a=['a\\0b','c'];a.join('|')==='a\\0b|c';");
    check("let a=['\\ud800','x'];a.join('')==='\\ud800x';");
    check("let a=[1,2];let f=a.join;try{f();}catch(e){e.name==='TypeError';}");
    check("let a=[];a.join=4;a.join===4 && a['join']===4;");
    const char *bad[]={"[{}].join();","[1/2].join();","[1].join({});"};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];++i){sb_script_result r={0};assert(sb_script_run(bad[i],strlen(bad[i]),NULL,&r)==SB_SCRIPT_TYPE);sb_script_result_dispose(&r);}
    const char *stress="let a=['a',null,'b'];let i=0;while(i<1000){let s=a.join('|');i=i+1;}a.join('|')==='a||b';";
    sb_script_options o=sb_script_defaults();o.memory_bytes=65536;sb_script_result r={0};
    assert(sb_script_run(stress,strlen(stress),&o,&r)==SB_SCRIPT_OK && r.kind==SB_SCRIPT_BOOLEAN && r.number==1);sb_script_result_dispose(&r);
    budget();puts("primitive array join passed");return 0;
}
