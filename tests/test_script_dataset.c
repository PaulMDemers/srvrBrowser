#include <srvr_browser/script_dom.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static sb_metrics measure(void *ctx, int size, const char *text) { (void)ctx; return (sb_metrics){(int)strlen(text)*5,size,0}; }
static void call(sb_script_realm *r,const char *name,sb_script_status expected,int truth) {
    sb_script_result result={0}; sb_script_status s=sb_script_realm_call(r,name,strlen(name),&result);
    if(s!=expected || (truth && (result.kind!=SB_SCRIPT_BOOLEAN || result.number!=1))) fprintf(stderr,"%s: %s (%s)\n",name,sb_script_status_name(s),result.message);
    assert(s==expected); if(truth) assert(result.kind==SB_SCRIPT_BOOLEAN && result.number==1); sb_script_result_dispose(&result);
}
static void budget(void) {
    char html[12000]; size_t used=(size_t)snprintf(html,sizeof html,"<div id=a");
    for(int i=0;i<250;++i) {
        int n=snprintf(html+used,sizeof html-used," data-x%d='v'",i);
        assert(n>0 && (size_t)n<sizeof html-used); used+=(size_t)n;
    }
    int n=snprintf(html+used,sizeof html-used,"></div>"); assert(n>0); used+=(size_t)n;
    const char script[]="let d=document.getElementById('a').dataset;function dot(){return d.missing;}function computed(){return d['missing'];}function intact(){return true;}";
    sb_view *v=sb_view_create(measure,NULL,NULL); assert(v && !sb_view_load_html(v,html,used) && !sb_view_layout(v,320));
    sb_script_options options=sb_script_defaults(); options.steps=150;
    sb_script_realm *r=NULL; sb_script_result result={0}; assert(sb_script_dom_create(v,script,strlen(script),&options,&r,&result)==SB_SCRIPT_OK); sb_script_result_dispose(&result);
    call(r,"dot",SB_SCRIPT_LIMIT,0); call(r,"computed",SB_SCRIPT_LIMIT,0); call(r,"intact",SB_SCRIPT_OK,1); assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK); sb_view_destroy(v);
}
static void xml(void) {
    const char html[]="<html xmlns='http://www.w3.org/1999/xhtml'><head><title>x</title></head><body><div id='a' data-foo-bar='ok' data-BAD='bad' data-foo-BAR='wrong' data-_x='under'/></body></html>";
    const char script[]="let a=document.getElementById('a');function check(){return a.dataset.fooBar==='ok' && a.dataset.BAD==='bad' && a.dataset._x==='under' && a.dataset['fooBar']==='ok';}";
    sb_view *v=sb_view_create(measure,NULL,NULL); assert(v && !sb_view_load_xhtml(v,html,strlen(html)) && !sb_view_layout(v,320));
    sb_script_realm *r=NULL; sb_script_result result={0}; assert(sb_script_dom_create(v,script,strlen(script),NULL,&r,&result)==SB_SCRIPT_OK); sb_script_result_dispose(&result);
    call(r,"check",SB_SCRIPT_OK,1); assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK); sb_view_destroy(v);
}
int main(void) {
    const char html[]="<div id=a data-foo-bar='one' DATA-COLOR='red' data--foo='start' data-_x='under' data-empty='' data-foo-bar='later' data-long-name='café' data-café='accent' data-😀='face' data-0='zero' data-true='yes' data-constructor='ctor'></div><div id=b data-foo-bar='two'></div>";
    const char script[]="let a=document.getElementById('a');let b=document.getElementById('b');let d=a.dataset;"
        "function check(){return d===a.dataset && d!==b.dataset && d.fooBar==='one' && b.dataset.fooBar==='two' && d.color==='red' && "
        "d.Foo==='start' && d._x==='under' && d.empty==='' && d.longName==='café' && d.missing===undefined;}"
        "function computed(){let key='foo'+'Bar';return d[key]==='one' && d['café']==='accent' && d['😀']==='face' && d['nope']===undefined && d['foo-bar']===undefined && d['\\ud800']===undefined && d['foo\\u0000bar']===undefined && d[0]==='zero' && d[true]==='yes' && d[null]===undefined && d[undefined]===undefined && d['constructor']==='ctor' && d['longName']==='café';}"
        "function proto(){return d['__proto__'];}"
        "function write(){d.fooBar='bad';}function indexWrite(){d[0]='bad';}function keyWrite(){d['fooBar']='bad';}"
        "function stage(){a.className='updated';return d.fooBar==='one' && d===a.dataset;}"
        "function bad(){a.className='bad';d.fooBar='bad';}function intact(){return a.className==='updated' && d.fooBar==='one';}"
        "function churn(){let i=0;while(i<80){let x=document.querySelectorAll('div');i=i+1;}return d.fooBar==='one' && d===a.dataset;}";
    sb_view *v=sb_view_create(measure,NULL,NULL); assert(v && !sb_view_load_html(v,html,strlen(html)) && !sb_view_layout(v,320));
    sb_script_options options=sb_script_defaults(); options.memory_bytes=262144;
    sb_script_realm *r=NULL; sb_script_result result={0}; assert(sb_script_dom_create(v,script,strlen(script),&options,&r,&result)==SB_SCRIPT_OK); sb_script_result_dispose(&result);
    call(r,"check",SB_SCRIPT_OK,1); call(r,"computed",SB_SCRIPT_OK,1); call(r,"proto",SB_SCRIPT_TYPE,0); call(r,"stage",SB_SCRIPT_OK,1); assert(sb_script_dom_flush(r)==SB_SCRIPT_OK); call(r,"check",SB_SCRIPT_OK,1);
    call(r,"churn",SB_SCRIPT_OK,1); call(r,"bad",SB_SCRIPT_TYPE,0); call(r,"intact",SB_SCRIPT_OK,1); call(r,"write",SB_SCRIPT_TYPE,0); call(r,"indexWrite",SB_SCRIPT_TYPE,0); call(r,"keyWrite",SB_SCRIPT_TYPE,0); call(r,"check",SB_SCRIPT_OK,1);
    assert(!sb_view_load_html(v,"<p>new</p>",10)); call(r,"check",SB_SCRIPT_INVALID,0); call(r,"computed",SB_SCRIPT_INVALID,0); assert(sb_script_realm_destroy(r)==SB_SCRIPT_OK); sb_view_destroy(v); xml(); budget();
    puts("dataset reads passed"); return 0;
}
