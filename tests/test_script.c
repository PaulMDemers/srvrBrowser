#include <srvr_browser/script.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static sb_script_result run(const char *source, sb_script_status expected) {
    sb_script_result result;
    sb_script_status status = sb_script_run(source, strlen(source), NULL, &result);
    if (status != expected) {
        fprintf(stderr, "source %s: got %s at %zu, expected %s\n", source,
                sb_script_status_name(status), result.offset, sb_script_status_name(expected));
        abort();
    }
    return result;
}

static void number(const char *source, double expected) {
    sb_script_result result = run(source, SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_NUMBER && result.number == expected);
    if (expected == 0) assert(!!signbit(result.number) == !!signbit(expected));
}
static void kind(const char *source, sb_script_kind expected) {
    assert(run(source, SB_SCRIPT_OK).kind == expected);
}
static void boolean(const char *source, int expected) {
    sb_script_result result = run(source, SB_SCRIPT_OK);
    assert(result.kind == SB_SCRIPT_BOOLEAN && result.number == expected);
}
static void error_at(const char *source, sb_script_status status, size_t offset) {
    assert(run(source, status).offset == offset);
}
static int cancel(void *context) {
    ++*(unsigned *)context;
    return 1;
}
static void limited(const char *source, sb_script_options options) {
    sb_script_result result;
    assert(sb_script_run(source, strlen(source), &options, &result) == SB_SCRIPT_LIMIT);
}

typedef struct {
    sb_script_result *outer;
    int invoked, nested_ok;
} cancel_context;
static int cancel_during_work(void *opaque) {
    cancel_context *context = opaque;
    if (context->outer->steps < 3) return 0;
    ++context->invoked;
    sb_script_result nested;
    context->nested_ok = sb_script_run("6 * 7;", 6, NULL, &nested) == SB_SCRIPT_OK &&
                         nested.kind == SB_SCRIPT_NUMBER && nested.number == 42;
    return 1;
}

static void budget_boundaries(void) {
    const char *source = "let a = 1; a;";
    const size_t length = strlen(source);
    sb_script_result result;
    sb_script_options opts = sb_script_defaults();
    assert(sb_script_run(source, length, &opts, &result) == SB_SCRIPT_OK);
    size_t steps = result.steps, memory = result.memory_bytes;
    assert(steps > 0 && memory > 0);
    opts.source_bytes = length;
    opts.tokens = 7;
    opts.bindings = 1;
    opts.depth = 1;
    opts.steps = steps;
    opts.memory_bytes = memory;
    assert(sb_script_run(source, length, &opts, &result) == SB_SCRIPT_OK);
    sb_script_options less = opts;
    less.source_bytes--; limited(source, less);
    less = opts; less.tokens--; limited(source, less);
    less = opts; less.bindings--; limited(source, less);
    less = opts; less.depth--; limited(source, less);
    less = opts; less.steps--; limited(source, less);
    less = opts; less.memory_bytes--; limited(source, less);

    char nested[300];
    for (size_t count = 127; count <= 128; ++count) {
        memset(nested, '(', count);
        nested[count] = '1';
        memset(nested + count + 1, ')', count);
        nested[count * 2 + 1] = ';';
        nested[count * 2 + 2] = 0;
        assert(sb_script_run(nested, strlen(nested), NULL, &result) ==
               (count == 127 ? SB_SCRIPT_OK : SB_SCRIPT_LIMIT));
    }
    const size_t operators = 4000;
    char *flat = malloc(operators * 2 + 3);
    assert(flat);
    size_t at = 0;
    flat[at++] = '1';
    for (size_t i = 0; i < operators; ++i) { flat[at++] = '+'; flat[at++] = '1'; }
    flat[at++] = ';'; flat[at] = 0;
    number(flat, (double)operators + 1);
    free(flat);

    /* All 128 distinct names hash to bucket zero with 128 declaration slots. */
    char *collision = malloc(20000);
    assert(collision);
    at = 0;
    unsigned found = 0;
    char selected[3][32] = {{0}};
    for (unsigned candidate = 0; found < 128; ++candidate) {
        char name[32];
        int n = snprintf(name, sizeof name, "n%u", candidate);
        assert(n > 0 && (size_t)n < sizeof name);
        size_t hash = 0;
        for (int j = 0; j < n; ++j) hash = hash * 31 + (unsigned char)name[j];
        if (hash % 128) continue;
        if (found == 0 || found == 64 || found == 127)
            strcpy(selected[found == 0 ? 0 : found == 64 ? 1 : 2], name);
        int written = snprintf(collision + at, 20000 - at, "let %s=%u;", name, found);
        assert(written > 0 && (size_t)written < 20000 - at);
        at += (size_t)written;
        ++found;
    }
    assert(sb_script_run(collision, at, NULL, &result) == SB_SCRIPT_OK);
    size_t declaration_steps = result.steps;
    int written = snprintf(collision + at, 20000 - at, "%s;", selected[0]);
    assert(written > 0 && (size_t)written < 20000 - at);
    opts = sb_script_defaults();
    opts.steps = declaration_steps + 50;
    assert(sb_script_run(collision, at + (size_t)written, &opts, &result) == SB_SCRIPT_LIMIT &&
           result.offset == at && result.kind == SB_SCRIPT_UNDEFINED);
    written = snprintf(collision + at, 20000 - at,
                       "%s=%s+1;%s=%s+1;%s=%s+1;%s+%s+%s;",
                       selected[0], selected[0], selected[1], selected[1],
                       selected[2], selected[2], selected[0], selected[1], selected[2]);
    assert(written > 0 && (size_t)written < 20000 - at);
    number(collision, 194);
    free(collision);

    cancel_context context = {.outer = &result};
    opts = sb_script_defaults(); opts.cancelled = cancel_during_work; opts.context = &context;
    assert(sb_script_run("1; 2 + 3;", 9, &opts, &result) == SB_SCRIPT_CANCELLED);
    assert(context.invoked == 1 && context.nested_ok && result.steps >= 3 &&
           result.kind == SB_SCRIPT_UNDEFINED);
    assert(sb_script_run("1; missing;", 11, NULL, &result) == SB_SCRIPT_REFERENCE &&
           result.kind == SB_SCRIPT_UNDEFINED);
    number("40 + 2;", 42);
}

static int cancel_loop(void *opaque) {
    sb_script_result *result = opaque;
    return result->steps >= 50;
}

static void control_flow(void) {
    number("1; {}", 1);
    kind("1; if (true) {}", SB_SCRIPT_UNDEFINED);
    number("if (true) if (false) 1; else 2;", 2);
    (void)run("if (false) {let a; let a;}", SB_SCRIPT_SYNTAX);
    (void)run("let n=1; {n; let n=2;}", SB_SCRIPT_REFERENCE);
    kind("1; while (false) 2;", SB_SCRIPT_UNDEFINED);
    number("let i=0; while (i<3) {let x=i; i=i+1; x;}", 2);
    (void)run("let i=0; while (i<2) {if (i===1) x; let x=i; i=i+1;}",
              SB_SCRIPT_REFERENCE);
    number("let x=1; {let x=2; {const x=3; x;} x;} x;", 1);
    number("let x=1; {x=4;} x;", 4);
    (void)run("{let local=1;} local;", SB_SCRIPT_REFERENCE);
    number("{let undefined=5; undefined;} 8;", 8);
    number("{let Infinity=5; Infinity;}", 5);
    boolean("{let NaN=5; NaN===5;} NaN===NaN;", 0);
    number("let i=0; while (i<3) {const x=i; i=i+1; x;}", 2);
    number("if (false) 1; else if (true) 4; else 5;", 4);
    number("let i=0; while (i<4) i=i+1; i;", 4);
    const char *bad[] = {"if (false) { let x=; }", "if (true) 1; else { let x=; }",
                         "while (false) { let x=; }", "if (true) let x=1;",
                         "if (false) 1; else const y=2;", "while (false) let x=1;",
                         "{let x; let x;}", "if (true) { 1; "};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) (void)run(bad[i], SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults();
    sb_script_result result, longer;
    const char *nested = "{if (true) while (false) 1;}";
    opts.depth = 4;
    assert(sb_script_run(nested, strlen(nested), &opts, &result) == SB_SCRIPT_OK);
    opts.depth = 3;
    assert(sb_script_run(nested, strlen(nested), &opts, &result) == SB_SCRIPT_LIMIT);
    const char *short_loop = "let i=0; while (i<1) {let x=i; i=i+1; x;}";
    const char *long_loop = "let i=0; while (i<9) {let x=i; i=i+1; x;}";
    assert(sb_script_run(short_loop, strlen(short_loop), NULL, &result) == SB_SCRIPT_OK);
    assert(sb_script_run(long_loop, strlen(long_loop), NULL, &longer) == SB_SCRIPT_OK);
    assert(result.memory_bytes == longer.memory_bytes && longer.steps > result.steps);
    opts = sb_script_defaults(); opts.steps = longer.steps;
    assert(sb_script_run(long_loop, strlen(long_loop), &opts, &result) == SB_SCRIPT_OK);
    opts.steps--;
    assert(sb_script_run(long_loop, strlen(long_loop), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED);
    const char *infinite = "1; while (true) {}";
    opts = sb_script_defaults(); opts.steps = 100;
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.steps == 100 && result.kind == SB_SCRIPT_UNDEFINED);
    opts = sb_script_defaults(); opts.cancelled = cancel_loop; opts.context = &result;
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_CANCELLED &&
           result.steps >= 50 && result.kind == SB_SCRIPT_UNDEFINED);
    number("let i=0; while(i<2) {i=i+1;} i;", 2);
}

static void short_circuit(void) {
    number("0 && missing;", 0);
    number("-0 && missing;", -0.0);
    number("7 || missing;", 7);
    number("-0 || 4;", 4);
    number("0 ?? 4;", 0);
    number("-0 ?? 4;", -0.0);
    number("null ?? 4;", 4);
    number("undefined ?? 8;", 8);
    boolean("false ?? true;", 0);
    boolean("true && false;", 0);
    number("0 || 2 && 3;", 3);
    number("0 ?? (1 || 2);", 0);
    number("(null ?? 0) || 3;", 3);
    number("null ?? (0 || 3);", 3);
    number("1 + 2 * 3 > 6 ? 8 : 9;", 8);
    number("false ? 1 : true ? 2 : 3;", 2);
    number("true ? false ? 1 : 2 : 3;", 2);
    number("let x=0; false && (x=1); true || (x=2); 0 ?? (x=3); x;", 0);
    number("let x=0; true && (x=1); false || (x=2); null ?? (x=3); x;", 3);
    number("true ? 11 : missing;", 11);
    number("false ? missing : 12;", 12);
    (void)run("false && (1 + );", SB_SCRIPT_SYNTAX);
    (void)run("true || (1 + );", SB_SCRIPT_SYNTAX);
    (void)run("true ? 1 : (1 + );", SB_SCRIPT_SYNTAX);
    (void)run("false ? (1 + ) : 2;", SB_SCRIPT_SYNTAX);
    const char *bad[] = {"null ?? 0 || 1;", "null ?? 0 && 1;", "0 || null ?? 1;",
                         "0 && null ?? 1;"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) (void)run(bad[i], SB_SCRIPT_SYNTAX);
    number("let i=0; while (i<4 && true) {i=i+1;} if (i===4 ? true : false) i; else 0;", 4);
    number("let x=0; while (x<4 ? 1 : 0) {x=x+1; 0 || x;} x;", 4);
    char nested[1400];
    for (size_t count = 127; count <= 128; ++count) {
        size_t at = 0;
        for (size_t i = 0; i < count; ++i) {
            memcpy(nested + at, "true?1:", 7);
            at += 7;
        }
        nested[at++] = '2'; nested[at++] = ';'; nested[at] = 0;
        sb_script_result result;
        assert(sb_script_run(nested, at, NULL, &result) ==
               (count == 127 ? SB_SCRIPT_OK : SB_SCRIPT_LIMIT));
    }
}

static void logical_assignments(void) {
    number("let x=0; let n=0; let y=(x &&= (n=1)); x*100+n*10+y;", 0);
    number("let x=2; let n=0; let y=(x &&= (n=3)); x*100+n*10+y;", 333);
    number("let x=2; let n=0; let y=(x ||= (n=3)); x*100+n*10+y;", 202);
    number("let x=0; let n=0; let y=(x ||= (n=3)); x*100+n*10+y;", 333);
    number("let x=null; let y=(x ?\?= 7); x*10+y;", 77);
    number("let x=0; let y=(x ?\?= 7); x*10+y;", 0);
    number("let x; let y=(x ?\?= 7); x*10+y;", 77);
    number("let x=0; let y=0; x ||= y ||= 4; x*10+y;", 44);
    number("const x=0; let n=0; x &&= (n=1); n;", 0);
    number("const x=1; let n=0; x ||= (n=1); n;", 0);
    number("const x=0; let n=0; x ?\?= (n=1); n;", 0);
    number("const x=0; let n=0; try{x ||= (n=3);}catch(e){} n;", 3);
    number("let a={x:0}; let n=0; function get(){n++; return a;} let y=(get().x ||= 8); n*100+a.x*10+y;", 188);
    number("let a={x:2}; let n=0; function get(){n++; return a;} let y=(get().x ||= missing); n*100+a.x*10+y;", 122);
    number("let a={x:0}; let b={x:9}; let old=a; a.x ||= (a=b).x; old.x*10+b.x;", 99);
    number("let a={x:2}; let n=0; a.x &&= (n=3); a.x*10+n;", 33);
    number("let a={x:null}; a.x ?\?= 4; a.x;", 4);
    number("let n=0; try{missing ||= (n=1);}catch(e){} n;", 0);
    number("let n=0; try{let a=null; a.x ||= (n=1);}catch(e){} n;", 0);
    (void)run("let x; {x ||= 1; let x;}", SB_SCRIPT_REFERENCE);
    (void)run("const x=1; x &&= 2;", SB_SCRIPT_TYPE);
    (void)run("const x=null; x ?\?= 2;", SB_SCRIPT_TYPE);
    (void)run("let x=0; x ||= (1+);", SB_SCRIPT_SYNTAX);
    (void)run("1 ||= 2;", SB_SCRIPT_SYNTAX);
    (void)run("eval ||= 2;", SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults();
    sb_script_result result;
    const char *pressure = "function make(){return {x:0};}"
        "function rhs(){let i=0; while(i<400){{let t={x:i}; i++;}} return 9;}"
        "make().x ||= rhs();";
    opts.memory_bytes = 24576;
    assert(sb_script_run(pressure, strlen(pressure), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 9);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults();
    const char *source = "let a={x:0}; a.x ||= 2;";
    opts.tokens = 3;
    assert(sb_script_run(source, strlen(source), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
}

static int cancel_prefixed_digits(void *context) {
    unsigned *polls = context;
    return ++*polls >= 4;
}

static void comma_operator(void) {
    number("1, 2, 3;", 3);
    number("let x=0; x=1, x+=2, x*2;", 6);
    number("let x=0; let y=(x=2,x+3); x*10+y;", 25);
    number("let x=0; if(x=1,x===1) x+=2; x;", 3);
    number("let i=0; while(i++, i<3) {} i;", 3);
    number("let i=0; do {i++;} while(i++,i<4); i;", 4);
    number("function f(){return 1,2,3;} f();", 3);
    number("let x=0; try{throw (x=2,7);}catch(e){x+=e;} x;", 9);
    number("function f(a,b){return a*10+b;} f((1,2),3);", 23);
    number("function f(a,b){return a*10+b;} f(1,2);", 12);
    number("let o={a:(1,2),b:3}; o.a*10+o.b;", 23);
    number("let a={x:1}; (0,a).x++; a.x;", 2);
    number("let a={x:1}; (0,a).x;", 1);
    number("let x=0; false && (x=1,x=2); x;", 0);
    number("let x=0; let y=(true ? (x=1,2) : 3); x*10+y;", 12);
    (void)run("missing,1;", SB_SCRIPT_REFERENCE);
    (void)run("let o={x:1}; (0,o.x)++;", SB_SCRIPT_SYNTAX);
    (void)run("let x=1; (0,x)++;", SB_SCRIPT_SYNTAX);
    (void)run("let x=1; (0,x)=2;", SB_SCRIPT_SYNTAX);
    number("let x=1, y=2; x+y;", 3);
    (void)run("1,;", SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    const char *source = "1,2,3;";
    opts.tokens = 2;
    assert(sb_script_run(source, strlen(source), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
}

static void computed_properties(void) {
    number("let o={x:3}; o['x'];", 3);
    number("let o={}; o['x']=4; o.x;", 4);
    number("let o={x:1}; o['x']=4; o.x;", 4);
    number("let o={}; o.x=5; o['x'];", 5);
    number("let o={}; o['🌙']=7; o['🌙'];", 7);
    number("let o={}; o['\\uD800']=8; o['\\uD800'];", 8);
    number("let o={}; o['a\\0b']=9; o['a\\0b'];", 9);
    number("let o={}; o['']=6; o[''];", 6);
    number("let o={}; o[0]=3; o['0'];", 3);
    number("let o={}; o[-0]=4; o['0'];", 4);
    number("let o={}; o[true]=5; o['true'];", 5);
    number("let o={}; o[null]=6; o['null'];", 6);
    number("let o={}; o[undefined]=7; o['undefined'];", 7);
    number("let o={}; o['a'+'b']=8; o['ab'];", 8);
    number("let o={inner:{x:9}}; o['inner']['x'];", 9);
    number("let n=0; let a={x:1}; function get(){n++; return a;} function key(){n+=10; return 'x';} get()[key()]=7; n*100+a.x;", 1107);
    number("let a={x:1}; let b={x:2}; let old=a; a['x']=(a=b).x; old.x*10+b.x;", 22);
    number("let o={}; let k=0; o[k++]=9; k*10+o['0'];", 19);
    number("let n=0; try{null[(n=1)]=(n=2);}catch(e){} n;", 2);
    number("let n=0; try{null[(n=1)];}catch(e){} n;", 1);
    number("let o={}; let x=(o['x']=8); x*10+o.x;", 88);
    number("let o={}; o[(1,'x')]=7; o.x;", 7);
    kind("let o={}; o['missing'];", SB_SCRIPT_UNDEFINED);
    number("let o={x:1}; o['x']+=1; o.x;", 2);
    number("let o={x:1}; o['x']++; o.x;", 2);
    number("let o={x:1}; ++o['x'];", 2);
    (void)run("let o={}; o[];", SB_SCRIPT_SYNTAX);
    (void)run("let o={}; o['x';", SB_SCRIPT_SYNTAX);
    (void)run("let o={}; o['__proto__'];", SB_SCRIPT_TYPE);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    const char *pressure = "let o={}; o['🌙']=17; let i=0; while(i<400)"
        "{{let t={}; t['x']=i; i++;}} o['🌙'];";
    opts.memory_bytes = 24576;
    assert(sb_script_run(pressure, strlen(pressure), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 17);
    sb_script_result_dispose(&result);
    sb_script_realm *realm = NULL;
    const char *first = "let o={}; o['dynamic']=6;";
    const char *second = "o.dynamic=o.dynamic+1; o['dynamic'];";
    assert(sb_script_realm_create(first, strlen(first), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_eval(realm, second, strlen(second), &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 7);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void literal_property_names(void) {
    number("let o={'name':7}; o.name;", 7);
    number("let o={\"name\":8}; o['name'];", 8);
    number("let o={'a\\x62':3}; o.ab;", 3);
    number("let o={'🌙':4,'a\\0b':5,'\\uD800':6}; o['🌙']*100+o['a\\0b']*10+o['\\uD800'];", 456);
    number("let o={'':9}; o[''];", 9);
    number("let o={2:5}; o['2'];", 5);
    number("let o={0x10:7,0b10:8,0o7:9,1_0:6}; o[16]*1000+o[2]*100+o[7]*10+o[10];", 7896);
    number("let o={0x10:1,16:2,'16':3}; o[16];", 3);
    number("let x=4; let o={x,'x':5,['x']:6,0b10:2}; o.x*10+o[2];", 62);
    number("let o={'x':1}; o.x=2; o['x']+=3; o.x;", 5);
    number("let n=0; let o={'a':(n=1),2:(n=n*10+2)}; n;", 12);
    (void)run("let o={'__proto__':1};", SB_SCRIPT_SYNTAX);
    (void)run("let o={'\\u005f_proto__':1};", SB_SCRIPT_SYNTAX);
    (void)run("let o={'x'};", SB_SCRIPT_SYNTAX);
    (void)run("let o={2};", SB_SCRIPT_SYNTAX);
    (void)run("let o={-1:2};", SB_SCRIPT_SYNTAX);
    (void)run("let o={0x20000000000000:1};", SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    const char *pressure = "let root={'🌙':17}; let i=0; while(i<300)"
        "{{let o={'x':i,0x10:i}; i++;}} root['🌙'];";
    opts.memory_bytes = 24576;
    assert(sb_script_run(pressure, strlen(pressure), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 17);
    sb_script_result_dispose(&result);
}

static void object_shorthand(void) {
    number("let a=3; let o={a}; o.a;", 3);
    number("let a=3,b=4; let o={a,b}; o.a*10+o.b;", 34);
    number("let a=3; let o={a,a:4}; o.a;", 4);
    number("let a=3; let o={a:4,a}; o.a;", 3);
    number("let a=3; let o={first:1,a,last:2,}; o.first*100+o.a*10+o.last;", 132);
    number("let a=2; {let a=7; let o={a}; o.a;}", 7);
    number("let k='x'; let o={[k]:7}; o.x;", 7);
    number("let o={[0]:3,[true]:4,[null]:5}; o['0']*100+o['true']*10+o['null'];", 345);
    number("let o={['🌙']:7,['a\\0b']:8}; o['🌙']*10+o['a\\0b'];", 78);
    number("let a=3; let o={a,['a']:4}; o.a;", 4);
    number("let a=3; let o={['a']:4,a}; o.a;", 3);
    number("let n=0; let o={[(n=1,'x')]:(n=n*10+2),y:(n=n*10+3)}; n;", 123);
    number("let n=0; let o={[n++]:n,[n++]:n}; o[0]*10+o[1];", 12);
    number("let o={}; let k='x'; let p={[k]:(o.x=5),o}; p.x+p.o.x;", 10);
    (void)run("let o={missing};", SB_SCRIPT_REFERENCE);
    (void)run("let o={x}; let x=1;", SB_SCRIPT_REFERENCE);
    (void)run("let o={x=1};", SB_SCRIPT_SYNTAX);
    (void)run("let o={[1,2]:3};", SB_SCRIPT_SYNTAX);
    (void)run("let o={['x']};", SB_SCRIPT_SYNTAX);
    (void)run("let o={['__proto__']:1};", SB_SCRIPT_TYPE);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    const char *pressure = "let root={['🌙']:17}; let i=0; while(i<300)"
        "{{let k='x'; let o={[k]:i,k}; i++;}} root['🌙'];";
    opts.memory_bytes = 24576;
    assert(sb_script_run(pressure, strlen(pressure), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 17);
    sb_script_result_dispose(&result);
    const char *program = "let n=0; function bad(){let o={[{}]:(n=1)};} function read(){return n;}";
    sb_script_realm *realm = NULL;
    assert(sb_script_realm_create(program, strlen(program), NULL, &realm, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "bad", 3, &result) == SB_SCRIPT_TYPE);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_call(realm, "read", 4, &result) == SB_SCRIPT_OK && result.number == 0);
    sb_script_result_dispose(&result);
    assert(sb_script_realm_destroy(realm) == SB_SCRIPT_OK);
}

static void computed_updates(void) {
    number("let o={x:4}; o['x']+=3; o['x']*=2; o.x;", 14);
    number("let o={x:2}; o['x'] **= 3; o.x;", 8);
    number("let o={x:7}; o['x'] &= 3; o.x;", 3);
    number("let o={x:'4'}; let old=o['x']++; old*10+o.x;", 45);
    number("let o={x:4}; let value=++o['x']; value*10+o.x;", 55);
    number("let o={x:4}; let old=o['x']--; old*10+o.x;", 43);
    number("let o={x:4}; let value=--o['x']; value*10+o.x;", 33);
    number("let o={x:0}; let n=0; let v=(o['x'] &&= (n=2)); n*10+v;", 0);
    number("let o={x:2}; let n=0; let v=(o['x'] ||= (n=3)); n*10+v;", 2);
    number("let o={x:null}; let n=0; let v=(o['x'] ?\?= (n=3)); n*10+v;", 33);
    number("let o={x:0}; let n=0; let v=(o['x'] ?\?= (n=3)); n*10+v;", 0);
    number("let n=0; let o={x:2}; function get(){n++; return o;} function key(){n+=10; return 'x';} get()[key()] += 5; n*100+o.x;", 1107);
    number("let n=0; let o={x:2}; function get(){n++; return o;} function key(){n+=10; return 'x';} let v=get()[key()]++; n*100+o.x*10+v;", 1132);
    number("let n=0; let o={x:2}; function get(){n++; return o;} function key(){n+=10; return 'x';} get()[key()] ||= (n=99); n*100+o.x;", 1102);
    number("let a={x:2}; let b={x:3}; let old=a; a['x'] += (a=b).x; old.x*10+b.x;", 53);
    number("let o={}; o['🌙']=2; o['🌙']++; o['🌙'];", 3);
    number("let o={}; o[0]=2; let k=0; o[k++] += 3; k*10+o[0];", 15);
    number("let o={x:2,y:3}; let k='x'; o[k]+=(k='y',5); o.x*10+o.y;", 73);
    number("let o={x:2,y:3}; let k='x'; o[k] ||= (k='y',5); o.x*10+o.y;", 23);
    number("let a={x:1},b={x:2}; (true?a:b)['x']++; a.x*10+b.x;", 22);
    number("let o={}; o['a\\0b']=2; ++o['a\\0b'];", 3);
    number("let n=0; try{null[(n=1)]+=(n=2);}catch(e){} n;", 1);
    (void)run("let o={x:1}; (0,o['x'])++;", SB_SCRIPT_SYNTAX);
    (void)run("let o={x:1}; (true ? o['x'] : o['x'])++;", SB_SCRIPT_SYNTAX);
    number("let o={x:1}; (0,o)['x']++; o.x;", 2);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    const char *pressure = "let root={x:0}; let i=0; while(i<300)"
        "{{let o={}; o['k']=i; root['x']+=1; i++;}} root.x;";
    opts.memory_bytes = 24576;
    assert(sb_script_run(pressure, strlen(pressure), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 300);
    sb_script_result_dispose(&result);
}

static void declaration_lists(void) {
    number("let a=1,b=2,c=3; a*100+b*10+c;", 123);
    number("const a=2,b=a+1; a*10+b;", 23);
    number("let a,b=3,c; a=1; c=2; a*100+b*10+c;", 132);
    number("let a=(1,2), b=a+1; a*10+b;", 23);
    number("let a={x:1,y:2}, b=a.x+a.y; b;", 3);
    number("function f(a,b){return a*10+b;} let x=f(2,3), y=x+1; x+y;", 47);
    number("let f=function(){let a=1,b=2; return a+b;}, x=4; f()+x;", 7);
    number("let a=1,b=2; {let a=4,b=a+1; b;} a*10+b;", 12);
    number("let a=1; for(let i=0,j=(1,2);i<2;i++,j++){a+=j;} a;", 6);
    (void)run("let a=b,b=1;", SB_SCRIPT_REFERENCE);
    (void)run("let x=x,y=1;", SB_SCRIPT_REFERENCE);
    (void)run("let a=1,b=a,c=c;", SB_SCRIPT_REFERENCE);
    (void)run("let a=1,a=2;", SB_SCRIPT_SYNTAX);
    (void)run("const a=1,b;", SB_SCRIPT_SYNTAX);
    (void)run("let a=1,;", SB_SCRIPT_SYNTAX);
    (void)run("let a=1,b=;", SB_SCRIPT_SYNTAX);
    (void)run("let a=1,b=2; const b=3;", SB_SCRIPT_SYNTAX);
    (void)run("const a=1,b=2; b=3;", SB_SCRIPT_TYPE);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    opts.bindings = 2;
    const char *three = "let a=1,b=2,c=3;";
    assert(sb_script_run(three, strlen(three), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.bindings = 2;
    const char *two = "let a={x:1,y:2},b=(1,2); b;";
    assert(sb_script_run(two, strlen(two), &opts, &result) == SB_SCRIPT_OK && result.number == 2);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.bindings = 1;
    const char *computed = "let x={a:7}[0,'a']; x;";
    assert(sb_script_run(computed, strlen(computed), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 7);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.bindings = 2;
    const char *computed_list = "let x={a:7}[0,'a'],y=x+1; y;";
    assert(sb_script_run(computed_list, strlen(computed_list), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 8);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.bindings = 1;
    const char *computed_for = "for(let x={a:7}[0,'a']; x>0; x=0) {}";
    assert(sb_script_run(computed_for, strlen(computed_for), &opts, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
}

static int cancel_decimal(void *context) {
    unsigned *polls = context;
    return ++*polls >= 8;
}
static void decimal_literals(void) {
    number("1.5;", 1.5);
    number(".5;", 0.5);
    number("1.;", 1.0);
    number("1e2;", 100.0);
    number("1.2e-3;", 0.0012);
    number("1_2.5_0e+1;", 125.0);
    number("-0.0;", -0.0);
    number("5e-324;", 5e-324);
    number("1.00000000000000011102230246251565404236316680908203125;", 1.0);
    number("1.000000000000000111022302462515654042363166809082031251;", nextafter(1.0, 2.0));
    char long_literal[1200];
    const char midpoint[] = "1.00000000000000011102230246251565404236316680908203125";
    size_t used = strlen(midpoint);
    memcpy(long_literal, midpoint, used);
    memset(long_literal + used, '0', 900); used += 900;
    long_literal[used++] = '1'; long_literal[used++] = ';'; long_literal[used] = 0;
    number(long_literal, nextafter(1.0, 2.0));
    long_literal[used - 2] = '0';
    number(long_literal, 1.0);
    sb_script_result bounded;
    sb_script_options options = sb_script_defaults();
    options.source_bytes = used - 1;
    assert(sb_script_run(long_literal, used, &options, &bounded) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&bounded);
    options = sb_script_defaults(); options.steps = 0;
    assert(sb_script_run(long_literal, used, &options, &bounded) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&bounded);
    unsigned polls = 0;
    options = sb_script_defaults(); options.cancelled = cancel_decimal; options.context = &polls;
    assert(sb_script_run(long_literal, used, &options, &bounded) == SB_SCRIPT_CANCELLED && polls >= 8);
    sb_script_result_dispose(&bounded);
    number("0.0e999999999999999999999999;", 0.0);
    number("1e-999999999999999999999999;", 0.0);
    boolean("1e309 > 1e308;", 1);
    boolean("let x={a:2}; x.a === 2 && .5 === 1/2;", 1);
    const char *bad[] = {"1e;", "1e+;", "1._0;", "1_.0;", ".5_;", "1.0__1;", "1e_1;", "1.0x;", "0_1.0;"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) (void)run(bad[i], SB_SCRIPT_SYNTAX);
}

static void numeric_separators(void) {
    number("1_000_000;", 1000000);
    number("10_0 + 1_0;", 110);
    number("0xCA_FE;", 51966);
    number("0X1_FF;", 511);
    number("0b10_10_01;", 41);
    number("0B0_1;", 1);
    number("0o12_34;", 668);
    number("0O0_7;", 7);
    number("9_007_199_254_740_991;", 9007199254740991.0);
    number("0x1f_ffff_ffff_ffff;", 9007199254740991.0);
    number("(0b1111_0000 & 0xff) >> 0b0_100;", 15);
    number("let x=1_0; x += 0o1_2; x;", 20);
    boolean("+'1_0' !== +'1_0';", 1);
    boolean("+'0x1_0' !== +'0x1_0';", 1);
    const char *bad[] = {"0_1;", "0_0;", "00_1;", "1_;", "1__2;", "1_a;",
                         "0x_1;", "0x1_;", "0x1__2;", "0x1_g;", "0b_1;",
                         "0b1_;", "0b1__0;", "0b1_2;", "0o_1;", "0o1_;",
                         "0o1__2;", "0o1_8;", "9_007_199_254_740_992;",
                         "0x20_0000_0000_0000;"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) (void)run(bad[i], SB_SCRIPT_SYNTAX);
    sb_script_result result; sb_script_options opts = sb_script_defaults();
    opts.tokens = 1;
    const char *source = "1_0 + 0x1_0;";
    assert(sb_script_run(source, strlen(source), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    char many[1029] = "0x00";
    for (size_t i = 4; i < 1026; ++i) many[i] = i % 2 ? '0' : '_';
    many[1026] = '0'; many[1027] = ';'; many[1028] = 0;
    unsigned polls = 0; opts = sb_script_defaults();
    opts.cancelled = cancel_prefixed_digits; opts.context = &polls;
    assert(sb_script_run(many, strlen(many), &opts, &result) == SB_SCRIPT_CANCELLED &&
           polls == 4 && result.offset > 2 && result.offset < 1026);
    sb_script_result_dispose(&result);
}

static void prefixed_integers(void) {
    number("0x0;", 0); number("0XfF;", 255);
    number("0b101010;", 42); number("0B111;", 7);
    number("0o755;", 493); number("0O17;", 15);
    number("0x0000002a;", 42);
    number("0x1fffffffffffff;", 9007199254740991.0);
    number("0o377777777777777777;", 9007199254740991.0);
    number("0b11111111111111111111111111111111111111111111111111111;", 9007199254740991.0);
    number("-0x10;", -16);
    number("(0xff & 0b1010) | 0o20;", 26);
    number("let x=0x80; x >>= 0b11; x;", 16);
    number("+'  0Xff  ';", 255);
    number("+'\\u00a00b101\\u2029';", 5);
    number("+'0O17';", 15);
    number("+'0x20000000000001';", 9007199254740992.0);
    boolean("+'-0x10' !== +'-0x10';", 1);
    boolean("+'+0b10' !== +'+0b10';", 1);
    boolean("+'0o8' !== +'0o8';", 1);
    boolean("+'0x' !== +'0x';", 1);
    boolean("+'0b1 0' !== +'0b1 0';", 1);
    const char *bad[] = {"0x;", "0b;", "0o;", "0b2;", "0b102;", "0o8;", "0o19;",
                         "0xg;", "0x1g;", "0x1.0;", "0b_1;", "0o1n;",
                         "0x20000000000000;", "0o400000000000000000;",
                         "0b100000000000000000000000000000000000000000000000000000;"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) (void)run(bad[i], SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    opts.tokens = 1;
    const char *source = "0x10 + 0b1;";
    assert(sb_script_run(source, strlen(source), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    char zeros[1028]; zeros[0] = '0'; zeros[1] = 'x';
    memset(zeros + 2, '0', 1024); zeros[1026] = ';'; zeros[1027] = 0;
    unsigned polls = 0;
    opts = sb_script_defaults(); opts.cancelled = cancel_prefixed_digits; opts.context = &polls;
    assert(sb_script_run(zeros, strlen(zeros), &opts, &result) == SB_SCRIPT_CANCELLED &&
           polls == 4 && result.offset > 2 && result.offset < 1026);
    sb_script_result_dispose(&result);
}

static void bitwise_operators(void) {
    number("~0;", -1);
    number("~'2';", -3);
    number("~Infinity;", -1);
    number("4294967295 | 0;", -1);
    number("4294967296 | 0;", 0);
    number("2147483648 | 0;", -2147483648.0);
    number("(-1) >>> 0;", 4294967295.0);
    number("(-2147483648) >> 31;", -1);
    number("1 << 31;", -2147483648.0);
    number("1 << 32;", 1);
    number("1 << -1;", -2147483648.0);
    number("(-8) >> 2;", -2);
    number("(-1) >>> 33;", 2147483647.0);
    number("(0-3/2) | 0;", -1);
    number("'7' & '3';", 3);
    number("NaN ^ Infinity;", 0);
    number("1 | 2 ^ 3 & 1;", 3);
    number("1 + 2 << 2;", 12);
    number("1 << 2 + 1;", 8);
    number("1 | 2 === 2;", 1);
    number("0 || 1 | 2;", 3);
    number("1 && 2 | 4;", 6);
    number("let x=15; x &= 6; x |= 8; x ^= 3; x;", 13);
    number("let x=1; x <<= 31; x >>= 30; x >>>= 1; x;", 2147483647.0);
    number("let a={x:3}; let n=0; function get(){n++; return a;} get().x <<= 2; n*100+a.x;", 112);
    number("let a={x:7}; let b={x:2}; let old=a; a.x &= (a=b).x; old.x*10+b.x;", 22);
    (void)run("const x=1; x |= 2;", SB_SCRIPT_TYPE);
    (void)run("missing <<= 1;", SB_SCRIPT_REFERENCE);
    (void)run("~2 ** 2;", SB_SCRIPT_SYNTAX);
    (void)run("1 >>>> 2;", SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    const char *source = "let a={x:2}; a.x >>>= 1;";
    opts.tokens = 3;
    assert(sb_script_run(source, strlen(source), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
}

static void exponentiation(void) {
    number("2 ** 3 ** 2;", 512);
    number("2 * 3 ** 2 + 1;", 19);
    number("2 ** -2;", 0.25);
    number("(-2) ** 3;", -8);
    number("(-2) ** 2;", 4);
    number("let x=2; ++x ** 2;", 9);
    number("let x=2; x **= 3; x;", 8);
    number("let x='3'; x **= '2'; x;", 9);
    number("'2' ** '3';", 8);
    number("let a={x:2}; let n=0; function get(){n++; return a;} get().x **= 3; n*100+a.x;", 108);
    number("let a={x:2}; let b={x:3}; let old=a; a.x **= (a=b).x; old.x*10+b.x;", 83);
    number("NaN ** 0;", 1);
    number("1 / ((-0) ** 3);", -INFINITY);
    number("1 / ((-0) ** 2);", INFINITY);
    number("1 / ((-Infinity) ** -3);", -INFINITY);
    boolean("(1 ** NaN) !== (1 ** NaN);", 1);
    boolean("((-1) ** Infinity) !== ((-1) ** Infinity);", 1);
    boolean("((-2) ** (1/2)) !== ((-2) ** (1/2));", 1);
    (void)run("-2 ** 2;", SB_SCRIPT_SYNTAX);
    (void)run("+2 ** 2;", SB_SCRIPT_SYNTAX);
    (void)run("!2 ** 2;", SB_SCRIPT_SYNTAX);
    (void)run("2 ** -2 ** 2;", SB_SCRIPT_SYNTAX);
    (void)run("2 *** 3;", SB_SCRIPT_SYNTAX);
    (void)run("const x=2; x **= 3;", SB_SCRIPT_TYPE);
    (void)run("missing **= 3;", SB_SCRIPT_REFERENCE);
    sb_script_options opts = sb_script_defaults(); sb_script_result result;
    const char *source = "let a={x:2}; a.x **= 3;";
    opts.tokens = 3;
    assert(sb_script_run(source, strlen(source), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
}

static void do_while_loop(void) {
    number("let i=0; do {i++;} while(false); i;", 1);
    number("let i=0; do {i++;} while(i<3); i;", 3);
    number("let i=0; let checks=0; do {i++; continue;} while((checks+=1)<3); checks*10+i;", 33);
    number("let i=0; let checks=0; do {i++; break;} while((checks+=1)<3); checks*10+i;", 1);
    number("let i=0; let s=0; do {i++; {let x=i; if(x===2) continue; s+=x;}} while(i<3); s;", 4);
    number("let i=0; let n=0; do {i++; do {n++; break;} while(true);} while(i<3); n;", 3);
    number("let i=0; let n=0; while(i<3){i++; do {n++; continue;} while(false);} n;", 3);
    number("let i=0; do {i++; if(i===2) continue; i;} while(i<3);", 3);
    number("do {7; break;} while(false);", 7);
    number("let x=0; do {let x=9; continue;} while(x++<2); x;", 3);
    number("let x=0; do {if(x===0){x++; continue;} if(x===1){x++; continue;} break;} while(x<4); x;", 2);
    number("let x=0; do {for(let i=0;i<2;i++){if(i===0) continue; x++;} if(x===2) break;} while(true); x;", 2);
    kind("1; do {} while(false);", SB_SCRIPT_UNDEFINED);
    number("function f(){do {return 9;} while(true);} f();", 9);
    number("let n=0; try{do {throw 3;} while(false);}catch(e){n=e;} n;", 3);
    (void)run("do {} while(false)", SB_SCRIPT_SYNTAX);
    (void)run("do {}", SB_SCRIPT_SYNTAX);
    (void)run("do {} while false;", SB_SCRIPT_SYNTAX);
    (void)run("do {} while();", SB_SCRIPT_SYNTAX);
    (void)run("do let x=1; while(false);", SB_SCRIPT_SYNTAX);
    (void)run("do {} while(false); continue;", SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults();
    sb_script_result result;
    const char *infinite = "do {continue;} while(true);";
    opts.steps = 100;
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.steps == 100);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.tokens = 3;
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
}

static void classic_for(void) {
    number("let sum=0; for(let i=0; i<5; i++){sum+=i;} sum;", 10);
    number("let i=0; let s=0; for(i=0; i<4; i++){if(i===2) continue; s+=i;} s*10+i;", 44);
    number("let i=0; for(;;){i++; if(i===3) break;} i;", 3);
    number("let sum=0; for(let i=0,j=1; i<3; i++,j++){sum+=j;} sum;", 6);
    number("let i=0; let j=0; for(i=0,j=0; i<3; i++,j+=2) {} j;", 6);
    number("let s=0; for(let i=0;i<3;i++){for(let j=0;j<3;j++){if(j===1) continue; s+=1;}} s;", 6);
    number("let i=8; for(let i=0;i<2;i++){} i;", 8);
    number("for(const n=3;;){n; break;}", 3);
    number("let i=0; for(;i<3;i++) {i;}", 2);
    kind("1; for(;false;) 2;", SB_SCRIPT_UNDEFINED);
    (void)run("for(let i=i;false;){}", SB_SCRIPT_REFERENCE);
    (void)run("for(let i=0;i<1;i++){} i;", SB_SCRIPT_REFERENCE);
    (void)run("for(const i=0;;i++){continue;}", SB_SCRIPT_TYPE);
    (void)run("for(const i;;){}", SB_SCRIPT_SYNTAX);
    (void)run("for(let i=0,i=1;;){}", SB_SCRIPT_SYNTAX);
    (void)run("for(let i=0;i<3;i++) let x=1;", SB_SCRIPT_SYNTAX);
    (void)run("for(let i in x){}", SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults();
    sb_script_result result;
    const char *infinite = "for(;;) continue;";
    opts.steps = 100;
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.steps == 100);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.bindings = 1;
    const char *two_bindings = "for(let a=0,b=1;false;){}";
    assert(sb_script_run(two_bindings, strlen(two_bindings), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.tokens = 3;
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
}

static void loop_control(void) {
    number("let i=0; while (true) {i=i+1; if (i===3) break;} i;", 3);
    number("let i=0; let sum=0; while (i<5) {i=i+1; if (i===3) continue; sum=sum+i;} sum;", 12);
    number("let i=0; let sum=0; while (i<4) {i=i+1; if (i===2) break; if (i===3) break; sum=sum+i;} sum;", 1);
    number("let i=0; let n=0; while (i<3) {i=i+1; while (true) {n=n+1; break;}} n;", 3);
    number("let i=0; let sum=0; while (i<3) {i=i+1; let j=0; while (j<3) {j=j+1; if (j===2) continue; sum=sum+1;}} sum;", 6);
    number("let i=0; let sum=0; while (i<3) {i=i+1; {let x=i; if (x===2) continue; sum=sum+x;}} sum;", 4);
    const char *bad[] = {"break;", "continue;", "if (false) break;",
                         "if (false) continue;", "while (true) {break}",
                         "while (true) {continue}", "while (true) break label;",
                         "while (true) continue label;"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) (void)run(bad[i], SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults();
    sb_script_result result;
    opts.steps = 100;
    const char *infinite = "while (true) continue;";
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.steps == 100 && result.kind == SB_SCRIPT_UNDEFINED);
    number("while (true) break; 7;", 7);
}

static void functions(void) {
    number("double(6); function double(x) { return x*2; }", 12);
    kind("function f(x) { x+1; } f(3);", SB_SCRIPT_UNDEFINED);
    kind("function f(a,b) { return b; } f(3);", SB_SCRIPT_UNDEFINED);
    (void)run("function f(x) { let x=0; return x; } f(1);", SB_SCRIPT_SYNTAX);
    number("function f(x) { return x; } let n=0; f(n=n+1,n=n+1); n;", 2);
    number("let x=1; function read() { return x; } {let x=9; read();}", 1);
    number("function sum(n) { let a=n; if (n<=0) return 0; return a+sum(n-1); } sum(10);", 55);
    (void)run("let f=0; f(missing);", SB_SCRIPT_REFERENCE);
    (void)run("let f=0; f(42);", SB_SCRIPT_TYPE);
    kind("function f() {} f;", SB_SCRIPT_FUNCTION);
    number("function f(x){return x+1;} let alias=f; alias(4);", 5);
    boolean("function f(){} let alias=f; f===alias;", 1);
    boolean("function f(){} function g(){} f===g;", 0);
    number("9; function f() {}", 9);
    number("function f(){return 3; missing;} f();", 3);
    kind("function f(){return;} f();", SB_SCRIPT_UNDEFINED);
    number("let x=2; function f(x){x=x+1; return x;} f(4); x;", 2);
    number("function f(x){let n=x; n=n+1; return n;} f(1)+f(1);", 4);
    number("let x=1; function f(){x=x+1;} f(); f(); x;", 3);
    number("function f(a,b){return a+b;} f(1,2,3,4);", 3);
    (void)run("function f(a,a){return a;}", SB_SCRIPT_SYNTAX);
    (void)run("function f(){function g(){}}", SB_SCRIPT_SYNTAX);
    (void)run("while(false){function f(){}}", SB_SCRIPT_SYNTAX);
    (void)run("return 1;", SB_SCRIPT_SYNTAX);
    (void)run("function f(){return\n1;}", SB_SCRIPT_SYNTAX);
    (void)run("function f(){return\r1;}", SB_SCRIPT_SYNTAX);
    (void)run("function f(){return\r\n1;}", SB_SCRIPT_SYNTAX);
    (void)run("function f(){return /* newline\n */ 1;}", SB_SCRIPT_SYNTAX);
    number("function f(){return /* same line */ 4;} f();", 4);
    (void)run("function f(){} f+1;", SB_SCRIPT_TYPE);
    (void)run("function f(){} -f;", SB_SCRIPT_TYPE);
    boolean("function f(){} !f;", 0);
    number("function f(){} if(f) 7; else 8;", 7);
    (void)run("function f(){break;} while(false) {}", SB_SCRIPT_SYNTAX);
    (void)run("function f(){continue;} while(false) {}", SB_SCRIPT_SYNTAX);
    (void)run("missing(unknown);", SB_SCRIPT_REFERENCE);
    error_at("missing(unknown);", SB_SCRIPT_REFERENCE, 0);
    sb_script_options opts = sb_script_defaults();
    sb_script_result result, longer;
    const char *recursive = "function f(n){if(n===0) return 1; return f(n-1);} f(2);";
    opts.call_depth = 3;
    assert(sb_script_run(recursive, strlen(recursive), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 1);
    opts.call_depth = 2;
    assert(sb_script_run(recursive, strlen(recursive), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED);
    opts.call_depth = 0;
    const char *one_call = "function f(){return 1;} f();";
    assert(sb_script_run(one_call, strlen(one_call), &opts, &result) == SB_SCRIPT_LIMIT);
    opts.call_depth = 1;
    assert(sb_script_run(one_call, strlen(one_call), &opts, &result) == SB_SCRIPT_OK);
    const char *short_calls = "function f(){let x=1; return x;} let i=0; while(i<1){f(); i=i+1;} i;";
    const char *long_calls = "function f(){let x=1; return x;} let i=0; while(i<9){f(); i=i+1;} i;";
    assert(sb_script_run(short_calls, strlen(short_calls), NULL, &result) == SB_SCRIPT_OK);
    assert(sb_script_run(long_calls, strlen(long_calls), NULL, &longer) == SB_SCRIPT_OK);
    assert(result.memory_bytes == longer.memory_bytes && longer.steps > result.steps);
    const char *memory_recursion =
        "function f(n){let a=n; let b=n+1; if(n===0) return a+b; return a+f(n-1);} f(20);";
    assert(sb_script_run(memory_recursion, strlen(memory_recursion), NULL, &result) == SB_SCRIPT_OK);
    size_t peak = result.memory_bytes, steps = result.steps;
    assert(peak > 0 && steps > 0);
    opts = sb_script_defaults(); opts.memory_bytes = peak;
    assert(sb_script_run(memory_recursion, strlen(memory_recursion), &opts, &result) == SB_SCRIPT_OK);
    opts.memory_bytes = peak - 1;
    assert(sb_script_run(memory_recursion, strlen(memory_recursion), &opts, &result) == SB_SCRIPT_LIMIT);
    for (size_t part = 0; part < 8; ++part) {
        opts.memory_bytes = (peak / 8) * part;
        assert(sb_script_run(memory_recursion, strlen(memory_recursion), &opts, &result) == SB_SCRIPT_LIMIT);
    }
    opts = sb_script_defaults(); opts.steps = steps;
    assert(sb_script_run(memory_recursion, strlen(memory_recursion), &opts, &result) == SB_SCRIPT_OK);
    opts.steps = steps - 1;
    assert(sb_script_run(memory_recursion, strlen(memory_recursion), &opts, &result) == SB_SCRIPT_LIMIT);
    const char *deep = "function f(n){if(n===0) return 1; return f(n-1);} f(200);";
    assert(sb_script_run(deep, strlen(deep), NULL, &result) == SB_SCRIPT_LIMIT);
    opts = sb_script_defaults(); opts.call_depth = 1000;
    assert(sb_script_run(deep, strlen(deep), &opts, &result) == SB_SCRIPT_OK && result.number == 1);
    const char *default_edge = "function f(n){if(n===0) return 1; return f(n-1);} f(127);";
    assert(sb_script_run(default_edge, strlen(default_edge), NULL, &result) == SB_SCRIPT_OK);
    opts = sb_script_defaults(); opts.cancelled = cancel_loop; opts.context = &result;
    const char *forever = "function f(){return f();} f();";
    assert(sb_script_run(forever, strlen(forever), &opts, &result) == SB_SCRIPT_CANCELLED &&
           result.steps >= 50 && result.kind == SB_SCRIPT_UNDEFINED);
    number("function f(x){return x*2;} f(6);", 12);
}

static void string_value(const char *source, const uint16_t *expected, size_t length) {
    sb_script_result result;
    sb_script_status status = sb_script_run(source, strlen(source), NULL, &result);
    assert(status == SB_SCRIPT_OK && result.kind == SB_SCRIPT_STRING &&
           result.string_length == length);
    for (size_t i = 0; i < length; ++i) assert(result.string[i] == expected[i]);
    sb_script_result_dispose(&result);
    sb_script_result_dispose(&result);
}

static void strings(void) {
    static const uint16_t hi_tokyo[] = {'H','i',' ',0x6771,0x4eac};
    static const uint16_t hi[] = {'H','i','!'};
    static const uint16_t count23[] = {'C','o','u','n','t',' ','2','3'};
    static const uint16_t count5[] = {'C','o','u','n','t',' ','5'};
    static const uint16_t nul[] = {'a',0,'b'};
    static const uint16_t surrogate[] = {0xd800};
    static const uint16_t escaped[] = {'a','\n','\t','\\','\'','"'};
    static const uint16_t primitives[] = {'t','r','u','e',',','f','a','l','s','e',',',
        'n','u','l','l',',','u','n','d','e','f','i','n','e','d',',','N','a','N',',',
        'I','n','f','i','n','i','t','y',',','-','I','n','f','i','n','i','t','y',',','0'};
    string_value("function f(name){return 'Hi ' + name;} f('東京');", hi_tokyo, 5);
    string_value("let x=''; function f(y){x=y+'!';} f('Hi'); x;", hi, 3);
    number("'🌙'.length;", 2);
    boolean("'🌙' === '\\uD83C\\uDF19';", 1);
    number("'a\\0b'.length;", 3);
    string_value("'a\\0b';", nul, 3);
    number("'\\uD800'.length;", 1);
    string_value("'\\uD800';", surrogate, 1);
    boolean("'a\\u0301' === 'á';", 0);
    boolean("'🌙' < '\\uE000';", 1);
    string_value("'Count ' + 2 + 3;", count23, 8);
    string_value("'Count ' + (2+3);", count5, 7);
    string_value("\"a\\n\\t\\\\'\\\"\";", escaped, 6);
    string_value("'' + true + ',' + false + ',' + null + ',' + undefined + ',' + NaN + ',' + Infinity + ',' + -Infinity + ',' + -0;",
                 primitives, sizeof primitives / sizeof primitives[0]);
    boolean("!'';", 1);
    boolean("!'0';", 0);
    boolean("'abc' === \"abc\";", 1);
    boolean("'abc' !== 'abd';", 1);
    boolean("'a' < 'aa';", 1);
    boolean("'b' > 'aa';", 1);
    number("let a='x'; let b=a; a=a+'z'; b.length;", 1);
    number("let a=''; let i=0; while(i<8){a=a+'x'; i=i+1;} a.length;", 8);
    number("function f(x){return x+'!';} let x=f('abc'); x.length;", 4);
    const char *bad[] = {"'unterminated", "'line\nnext';", "'\\xQ0';", "'\\u123';",
                         "'\\uZZZZ';", "'\\01';"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) (void)run(bad[i], SB_SCRIPT_SYNTAX);
    const char invalid_utf8[] = {'\'', (char)0xc0, (char)0xaf, '\'', ';'};
    sb_script_result result;
    assert(sb_script_run(invalid_utf8, sizeof invalid_utf8, NULL, &result) == SB_SCRIPT_SYNTAX);
    sb_script_result_dispose(&result);
    const char *program = "function f(x){return x+'!';} let x=''; let i=0; while(i<9){x=f(x); i=i+1;} x;";
    assert(sb_script_run(program, strlen(program), NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING && result.string_length == 9);
    size_t peak = result.memory_bytes, steps = result.steps;
    sb_script_result_dispose(&result);
    assert(peak && steps);
    sb_script_options opts = sb_script_defaults(); opts.memory_bytes = peak;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    opts.memory_bytes = peak - 1;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.steps = steps - 1;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_LIMIT);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.cancelled = cancel_loop; opts.context = &result;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_CANCELLED);
    sb_script_result_dispose(&result);
    sb_script_result_dispose(NULL);
    string_value("'Hi!';", hi, 3);
    static const uint16_t ab[] = {'a','b'};
    static const uint16_t smile[] = {0xd83c, 0xdf19, 'A'};
    string_value("'a\\\r\nb';", ab, 2);
    string_value("'\\u{1f319}\\x41';", smile, 3);
    (void)run("'ok'.;", SB_SCRIPT_SYNTAX);
    kind("(1).length;", SB_SCRIPT_UNDEFINED);
    sb_script_result nan_value = run("'x' * 2;", SB_SCRIPT_OK);
    assert(nan_value.kind == SB_SCRIPT_NUMBER && isnan(nan_value.number));
    number("+' 42 ';", 42);
    number("-'12';", -12);
    number("+'   ';", 0);
    number("-'';", -0.0);
    number("'8' - '3';", 5);
    number("'6' * 2;", 12);
    boolean("'10' < '2';", 1);
    boolean("'10' < 2;", 0);
    boolean("2 < '10';", 1);
    boolean("'3' >= 3;", 1);
    boolean("'bad' < 3;", 0);
    boolean("'2\\0' < 3;", 0);
    nan_value = run("+'1x';", SB_SCRIPT_OK);
    assert(nan_value.kind == SB_SCRIPT_NUMBER && isnan(nan_value.number));
    nan_value = run("+'2\\0';", SB_SCRIPT_OK);
    assert(nan_value.kind == SB_SCRIPT_NUMBER && isnan(nan_value.number));
    nan_value = run("+'Infinity';", SB_SCRIPT_OK);
    assert(nan_value.kind == SB_SCRIPT_NUMBER && isinf(nan_value.number) && nan_value.number > 0);
    nan_value = run("-'-Infinity';", SB_SCRIPT_OK);
    assert(nan_value.kind == SB_SCRIPT_NUMBER && isinf(nan_value.number) && nan_value.number > 0);
    error_at("'valid'; let a = ; @", SB_SCRIPT_SYNTAX, 17);
    static const uint16_t kept[] = {'k','e','p','t'};
    string_value("let x='ke'; while(true) {{let y=x+'pt'; x=y; break;}} x;", kept, 4);
    string_value("let x=''; let i=0; while(i<2) {{let y='ke'+'pt'; i=i+1; x=y; continue;}} x;", kept, 4);
    char mutable_source[] = "'kept';";
    assert(sb_script_run(mutable_source, strlen(mutable_source), NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING && result.string_length == 4);
    memset(mutable_source, 'x', sizeof mutable_source - 1);
    for (size_t i = 0; i < 4; ++i) assert(result.string[i] == kept[i]);
    sb_script_result_dispose(&result);
    const char *once = "let x=''; function f(){x='ke'+'pt'; return x+'!';} let i=0; while(i<1){f(); i=i+1;} x;";
    const char *nine = "let x=''; function f(){x='ke'+'pt'; return x+'!';} let i=0; while(i<9){f(); i=i+1;} x;";
    sb_script_result more;
    assert(sb_script_run(once, strlen(once), NULL, &result) == SB_SCRIPT_OK);
    assert(sb_script_run(nine, strlen(nine), NULL, &more) == SB_SCRIPT_OK);
    assert(result.memory_bytes == more.memory_bytes && more.steps > result.steps &&
           result.string_length == 4 && more.string_length == 4);
    sb_script_result_dispose(&result);
    sb_script_result_dispose(&more);
    char *large = malloc(8010);
    assert(large);
    size_t at = 0;
    large[at++] = '\'';
    memset(large + at, 'a', 4000); at += 4000;
    memcpy(large + at, "'+'", 3); at += 3;
    memset(large + at, 'b', 4000); at += 4000;
    large[at++] = '\''; large[at++] = ';'; large[at] = 0;
    assert(sb_script_run(large, at, NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING && result.string_length == 8000);
    size_t publication_steps = result.steps;
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.steps = publication_steps - 1;
    assert(sb_script_run(large, at, &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED && !result.string && result.string_length == 0);
    sb_script_result_dispose(&result);
    free(large);
    const char *scope_suffixes[] = {
        "'; {let a=s+s;} {let b=s+s;} 1;",
        "'; while(true){let a=s+s;break;} 1;",
        "'; let i=0; while(i<2){i=i+1;{let a=s+s;continue;}} 1;"
    };
    char *scope_program = malloc(2300);
    assert(scope_program);
    memcpy(scope_program, "let s='", 7);
    memset(scope_program + 7, 'x', 2048);
    for (size_t i = 0; i < sizeof scope_suffixes / sizeof scope_suffixes[0]; ++i) {
        strcpy(scope_program + 2055, scope_suffixes[i]);
        opts = sb_script_defaults(); opts.memory_bytes = 20000;
        assert(sb_script_run(scope_program, strlen(scope_program), &opts, &result) == SB_SCRIPT_OK &&
               result.kind == SB_SCRIPT_NUMBER && result.number == 1 && result.memory_bytes <= 20000);
        sb_script_result_dispose(&result);
    }
    free(scope_program);
}

static void compound_assignments(void) {
    number("let x=20; x+=4; x-=3; x*=2; x/=3; x%=5; x;", 4);
    number("let x=2; let y=3; x += y *= 4; x*10+y;", 152);
    number("let x=2; x += (x=7); x;", 9);
    boolean("let x='count '; x += 3; x === 'count 3';", 1);
    number("let a={x:2}; let b={x:10}; let n=0; function get(){n=n+1; return a;} get().x += (a=b).x; n*100+b.x;", 110);
    number("let a={x:2}; let b={x:10}; let old=a; a.x += (a=b).x; old.x*100+b.x;", 1210);
    number("let o={x:2}; o.x += (o.x=7); o.x;", 9);
    number("let n=0; try { missing += (n=1); } catch(e) {} n;", 0);
    number("let n=0; let o=null; try { o.x += (n=1); } catch(e) {} n;", 0);
    number("let n=0; const x=1; try { x += (n=2); } catch(e) {} n;", 2);
    number("let n=0; try { x += (n=1); let x=2; } catch(e) {} n;", 0);
    (void)run("eval += 1;", SB_SCRIPT_SYNTAX);
    (void)run("1 += 1;", SB_SCRIPT_SYNTAX);
    sb_script_options options = sb_script_defaults();
    options.depth = 2;
    limited("let x=0; x += x += x += 1;", options);
    /* The only reference to the receiver lives on the operand stack while
     * the RHS allocates enough discarded objects to force collection. */
    const char *gc = "function get(){return {x:2};} "
                     "function churn(){let i=0; let o; while(i<2000){o={x:i}; i=i+1;} return 5;} "
                     "get().x += churn();";
    options = sb_script_defaults(); options.memory_bytes = 24576;
    sb_script_result result;
    assert(sb_script_run(gc, strlen(gc), &options, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 7 && result.memory_bytes <= options.memory_bytes);
    sb_script_result_dispose(&result);
}

static void objects(void) {
    kind("({});", SB_SCRIPT_OBJECT);
    number("let x={a:1,b:2,}; x.a+x.b;", 3);
    number("let x={a:1,a:9}; x.a;", 9);
    kind("let x={}; x.missing;", SB_SCRIPT_UNDEFINED);
    number("let x={}; x.a=4; x.a;", 4);
    number("let x={a:{b:1}}; x.a.b=7; x.a.b;", 7);
    number("let a={}; let b={}; a.child=b; b.value=9; a.child.value;", 9);
    boolean("let a={}; let b=a; a===b;", 1);
    boolean("({})===({});", 0);
    boolean("!({});", 0);
    number("if ({a:1}) 5; else 6;", 5);
    boolean("let a={}; a.self=a; a.self===a;", 1);
    boolean("let a={}; let b={}; a.next=b; b.next=a; a.next.next===a;", 1);
    number("function f(x){return x+1;} let a={call:f}; a.call(4);", 5);
    number("function create(n){let x={value:n}; return x;} let a=create(4); let b=create(7); a.value+b.value;", 11);
    number("let a={value:1}; function f(x){x.value=3;} f(a); a.value;", 3);
    number("let a={n:0}; function f(x){return x;} f(a).n=8; a.n;", 8);
    number("let x=0; let a={first:(x=x+1),second:(x=x+1)}; a.first*10+a.second;", 12);
    kind("function f(){let x={a:1}; return x;} f();", SB_SCRIPT_OBJECT);
    const char *bad[] = {
                         "let x={if:1};", "let x={__proto__:1};", "let x={a:1,,};",
                         "let x={a 1};", "let x={a:};"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) (void)run(bad[i], SB_SCRIPT_SYNTAX);
    (void)run("({})+1;", SB_SCRIPT_TYPE);
    (void)run("-({});", SB_SCRIPT_TYPE);
    (void)run("({})<1;", SB_SCRIPT_TYPE);
    kind("(1).a;", SB_SCRIPT_UNDEFINED);
    kind("true.a;", SB_SCRIPT_UNDEFINED);
    kind("'abc'.a;", SB_SCRIPT_UNDEFINED);
    kind("function f(a,b){} f.missing;", SB_SCRIPT_UNDEFINED);
    number("function f(a,b){} f.length;", 2);
    number("function f(){} f.length;", 0);
    (void)run("(1).missing.next;", SB_SCRIPT_TYPE);
    (void)run("true.missing.next;", SB_SCRIPT_TYPE);
    (void)run("'abc'.missing.next;", SB_SCRIPT_TYPE);
    (void)run("null.a;", SB_SCRIPT_TYPE);
    (void)run("null.a=missing;", SB_SCRIPT_REFERENCE);
    (void)run("null.a.b=missing;", SB_SCRIPT_TYPE);
    (void)run("let x={}; x.a=missing;", SB_SCRIPT_REFERENCE);
    const char *program = "function make(n){return {value:n,next:{tag:'hi'}};} let a=make(7); a.self=a; a.next.value=a.value; a;";
    sb_script_result result;
    assert(sb_script_run(program, strlen(program), NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_OBJECT);
    size_t peak = result.memory_bytes, steps = result.steps;
    sb_script_result_dispose(&result);
    assert(peak > 0 && steps > 0);
    sb_script_options opts = sb_script_defaults();
    opts.memory_bytes = peak;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_OBJECT);
    sb_script_result_dispose(&result);
    opts.memory_bytes = peak - 1;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED && !result.string);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.steps = steps - 1;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED && !result.string);
    sb_script_result_dispose(&result);
    const char *infinite = "let a={}; while(true){a.next={}; a=a.next;}";
    opts = sb_script_defaults(); opts.cancelled = cancel_loop; opts.context = &result;
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_CANCELLED &&
           result.steps >= 50 && result.kind == SB_SCRIPT_UNDEFINED && !result.string);
    sb_script_result_dispose(&result);
    number("let x={a:6}; x.a*7;", 42);
#define LONG_KEY "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
    number("let x={" LONG_KEY "x:3," LONG_KEY "y:8}; x." LONG_KEY "x*10+x." LONG_KEY "y;", 38);
#undef LONG_KEY
    const char *garbage =
        "let root={child:{value:19},label:'live'};"
        "function work(n){let local={value:n}; let i=0;"
        "while(i<500){{let a={label:'discarded'+i}; a.self=a; i=i+1;}}"
        "return local.value+root.child.value;} function sum(o,n){return o.v+n;} sum({v:5},work(18));";
    opts = sb_script_defaults(); opts.memory_bytes = 24576;
    assert(sb_script_run(garbage, strlen(garbage), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 42 &&
           result.memory_bytes <= opts.memory_bytes);
    sb_script_result_dispose(&result);
    const char *retained =
        "let root={child:{value:19},label:'live'}; let i=0; let chain={};"
        "while(i<500){let a={label:'discarded'+i}; a.self=a; a.next=chain;"
        "chain=a; i=i+1;} root.child.value;";
    assert(sb_script_run(retained, strlen(retained), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED && result.memory_bytes <= opts.memory_bytes &&
           !strcmp(result.message, "memory limit exceeded"));
    sb_script_result_dispose(&result);
}

typedef struct {
    size_t calls, stop;
} throw_poll_state;
static int throw_poll(void *context) {
    throw_poll_state *state = context;
    return ++state->calls == state->stop;
}

static void explicit_throw(void) {
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_UNCAUGHT), "UncaughtException"));
    number("try {throw 7;} catch(e) {e;}", 7);
    boolean("try {throw false;} catch(e) {e;}", 0);
    kind("try {throw undefined;} catch(e) {e;}", SB_SCRIPT_UNDEFINED);
    kind("try {throw null;} catch(e) {e;}", SB_SCRIPT_NULL);
    static const uint16_t text[] = {'o','h'};
    string_value("try {throw 'oh';} catch(e) {e;}", text, 2);
    number("try {throw {x:4};} catch(e) {e.x;}", 4);
    number("function f(x){return x+1;} try {throw f;} catch(e) {e(6);}", 7);
    number("let x=1; try {throw 5;} catch(x) {x=x+2;} x;", 1);
    number("try {throw 5;} catch(e) {e=e+2; e;}", 7);
    number("try {try {throw 2;} catch(e) {throw e+3;}} catch(e) {e;}", 5);
    number("function f(n){if(n===0) throw 9; return 10+f(n-1);} try {5+f(40);} catch(e) {e+1;}", 10);
    number("function f(){throw {n:3};} function g(){return 4+f();} try {g();} catch(e) {e.n;}", 3);
    kind("1; try {} catch(e) {}", SB_SCRIPT_UNDEFINED);
    number("try {3;} catch(e) {4;}", 3);
    number("let i=0; while(i<3) {i=i+1; try {if(i===2) continue; if(i===3) break;} catch(e) {i=99;}} i;", 3);
    number("let i=0; while(i<3) {i=i+1; try {throw i;} catch(e) {if(e===2) continue; if(e===3) break;}} i;", 3);
    (void)run("try {throw 1;} catch(e) {let e;}", SB_SCRIPT_SYNTAX);
    (void)run("try {throw 1;} catch(e) {const e=2;}", SB_SCRIPT_SYNTAX);
    (void)run("try {} catch {}", SB_SCRIPT_SYNTAX);
    (void)run("try {} finally {}", SB_SCRIPT_SYNTAX);
    (void)run("try {} catch(e) {} finally {}", SB_SCRIPT_SYNTAX);
    (void)run("throw;", SB_SCRIPT_SYNTAX);
    (void)run("throw\n1;", SB_SCRIPT_SYNTAX);
    number("try {missing;} catch(e) {1;}", 1);
    number("try {null.a;} catch(e) {1;}", 1);
    sb_script_result uncaught = run("1; throw 7;", SB_SCRIPT_UNCAUGHT);
    assert(uncaught.offset == 3 && uncaught.kind == SB_SCRIPT_UNDEFINED && !uncaught.string);
    sb_script_result_dispose(&uncaught);
    error_at("function f(){throw 2;} f();", SB_SCRIPT_UNCAUGHT, 13);
    sb_script_options opts = sb_script_defaults();
    sb_script_result result;
    const char *caught = "function f(n){if(n===0) throw 'x'; return f(n-1);} try {f(12);} catch(e) {e.length;}";
    assert(sb_script_run(caught, strlen(caught), NULL, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_NUMBER && result.number == 1);
    size_t peak = result.memory_bytes, steps = result.steps;
    sb_script_result_dispose(&result);
    opts.memory_bytes = peak; opts.steps = steps;
    assert(sb_script_run(caught, strlen(caught), &opts, &result) == SB_SCRIPT_OK);
    sb_script_result_dispose(&result);
    opts.memory_bytes = peak - 1;
    assert(sb_script_run(caught, strlen(caught), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED && !result.string);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.steps = 100;
    const char *infinite = "try {while(true){}} catch(e) {1;}";
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.steps == 100 && result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    opts = sb_script_defaults(); opts.cancelled = cancel_loop; opts.context = &result;
    assert(sb_script_run(infinite, strlen(infinite), &opts, &result) == SB_SCRIPT_CANCELLED &&
           result.steps >= 50 && result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    number("try {throw 41;} catch(e) {e+1;}", 42);
    const char *cycle =
        "function f(){let a={text:'he'+'llo'}; a.self=a; throw a;}"
        "try {try {1+f();} catch(e) {throw e.self.text;}} catch(e) {e;}";
    static const uint16_t hello[] = {'h','e','l','l','o'};
    string_value(cycle, hello, 5);
    throw_poll_state state = {0, 0};
    opts = sb_script_defaults(); opts.cancelled = throw_poll; opts.context = &state;
    assert(sb_script_run(cycle, strlen(cycle), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING && result.string_length == 5);
    size_t polls = state.calls;
    assert(polls > 0 && polls < 500);
    sb_script_result_dispose(&result);
    for (size_t i = 1; i <= polls; ++i) {
        state.calls = 0; state.stop = i;
        assert(sb_script_run(cycle, strlen(cycle), &opts, &result) == SB_SCRIPT_CANCELLED &&
               result.kind == SB_SCRIPT_UNDEFINED && !result.string && result.string_length == 0);
        sb_script_result_dispose(&result);
    }
}

static void runtime_errors(void) {
    boolean("try {missing;} catch(e) {e.name==='ReferenceError';}", 1);
    boolean("try {missing;} catch(e) {e.message==='unknown identifier';}", 1);
    boolean("try {null.a;} catch(e) {e.name==='TypeError';}", 1);
    boolean("try {const a=1; a=2;} catch(e) {e.name==='TypeError';}", 1);
    boolean("try {let a=b; let b=1;} catch(e) {e.name==='ReferenceError';}", 1);
    boolean("try {(1)();} catch(e) {e.message==='value is not callable';}", 1);
    boolean("let x; try {missing;} catch(e) {x=e; e===x;}", 1);
    boolean("try {missing;} catch(e) {e.name='changed'; e.message='edited'; e.name==='changed' && e.message==='edited';}", 1);
    boolean("try {try {missing;} catch(e) {throw e;}} catch(e) {e.name==='ReferenceError';}", 1);
    boolean("function f(n){if(n===0) missing; return 3+f(n-1);} try {5+f(20);} catch(e) {e.name==='ReferenceError';}", 1);
    boolean("try {let f=0; f(missing);} catch(e) {e.name==='ReferenceError';}", 1);
    boolean("try {null.a=missing;} catch(e) {e.name==='ReferenceError';}", 1);
    boolean("try {null.a.b=missing;} catch(e) {e.name==='TypeError';}", 1);
    boolean("try {(1).a=2;} catch(e) {e.name==='TypeError';}", 1);
    kind("try {(1).a;} catch(e) {1;}", SB_SCRIPT_UNDEFINED);
    (void)run("try {({})+1;} catch(e) {1;}", SB_SCRIPT_TYPE);
    kind("try {let x={}; x['a'];} catch(e) {1;}", SB_SCRIPT_UNDEFINED);
    sb_script_result result = run("missing;", SB_SCRIPT_REFERENCE);
    assert(result.offset == 0 && !strcmp(result.message, "unknown identifier") &&
           result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    result = run("let x=0; x();", SB_SCRIPT_TYPE);
    assert(result.offset == 10 && !strcmp(result.message, "value is not callable") &&
           result.kind == SB_SCRIPT_UNDEFINED);
    sb_script_result_dispose(&result);
    const char *rethrow = "try {missing;} catch(e) {throw e;}";
    result = run(rethrow, SB_SCRIPT_UNCAUGHT);
    assert(result.offset == (size_t)(strstr(rethrow, "throw") - rethrow) &&
           result.kind == SB_SCRIPT_UNDEFINED && !result.string);
    sb_script_result_dispose(&result);
    const char *pressure =
        "try {missing;} catch(e) {let i=0; while(i<500) {{let a={s:'discard'+i};"
        "a.self=a; i=i+1;}} e.name==='ReferenceError' && e.message==='unknown identifier';}";
    sb_script_options opts = sb_script_defaults(); opts.memory_bytes = 24576;
    assert(sb_script_run(pressure, strlen(pressure), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_BOOLEAN && result.number == 1);
    sb_script_result_dispose(&result);
    const char *program = "function f(){missing;} try {2+f();} catch(e) {e.name;}";
    throw_poll_state state = {0, 0};
    opts = sb_script_defaults(); opts.cancelled = throw_poll; opts.context = &state;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING);
    size_t polls = state.calls, peak = result.memory_bytes;
    assert(polls > 0 && polls < 500 && peak > 0);
    sb_script_result_dispose(&result);
    for (size_t i = 1; i <= polls; ++i) {
        state.calls = 0; state.stop = i;
        assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_CANCELLED &&
               result.kind == SB_SCRIPT_UNDEFINED && !result.string && !result.string_length);
        sb_script_result_dispose(&result);
    }
    opts = sb_script_defaults();
    for (size_t cap = 0; cap < peak; ++cap) {
        opts.memory_bytes = cap;
        sb_script_status status = sb_script_run(program, strlen(program), &opts, &result);
        assert(result.memory_bytes <= cap);
        if (status == SB_SCRIPT_LIMIT) {
            assert(result.kind == SB_SCRIPT_UNDEFINED && !result.string && !result.string_length);
        } else {
            assert(status == SB_SCRIPT_OK && result.kind == SB_SCRIPT_STRING &&
                   result.string_length == strlen("ReferenceError"));
            for (size_t i = 0; i < result.string_length; ++i)
                assert(result.string[i] == (uint16_t)"ReferenceError"[i]);
        }
        sb_script_result_dispose(&result);
    }
    opts.memory_bytes = peak;
    assert(sb_script_run(program, strlen(program), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING);
    sb_script_result_dispose(&result);
    const char *rooted = "let saved; try {missing;} catch(e) {saved=e;} saved.name;";
    opts = sb_script_defaults();
    assert(sb_script_run(rooted, strlen(rooted), &opts, &result) == SB_SCRIPT_OK &&
           result.kind == SB_SCRIPT_STRING);
    size_t rooted_peak = result.memory_bytes;
    assert(rooted_peak > 0);
    sb_script_result_dispose(&result);
    opts.memory_bytes = rooted_peak - 1;
    assert(sb_script_run(rooted, strlen(rooted), &opts, &result) == SB_SCRIPT_LIMIT &&
           result.kind == SB_SCRIPT_UNDEFINED && !result.string);
    sb_script_result_dispose(&result);
    number("try {missing;} catch(e) {42;}", 42);
}

int main(void) {
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_OK), "OK"));
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_SYNTAX), "SyntaxError"));
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_REFERENCE), "ReferenceError"));
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_TYPE), "TypeError"));
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_LIMIT), "LimitError"));
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_CANCELLED), "Cancelled"));
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_INVALID), "InvalidArgument"));
    assert(!strcmp(sb_script_status_name(SB_SCRIPT_INVALID_CHARACTER), "InvalidCharacterError"));
    number("const minutes = 12; let total = minutes * 2; total = total + 3; total;", 27);
    number("1 - 2 - 3;", -4);
    number("-0;", -0.0);
    number("3; let n = 2;", 3);
    kind("let n; n;", SB_SCRIPT_UNDEFINED);
    number("1 + +2;", 3);
    number("(2 + 3) * 4 - 13 / 2;", 13.5);
    number("17 % 5;", 2);
    number("-17 % 5;", -2);
    number("let x = 1; let y; y = x = 9; y + x;", 18);
    number("; /* comment */ let x = 2; // comment\n x * 3; ;", 6);
    number("9007199254740991;", 9007199254740991.0);
    boolean("!0;", 1);
    boolean("!!1;", 1);
    boolean("null === null;", 1);
    boolean("undefined !== null;", 1);
    boolean("1 === true;", 0);
    boolean("1 !== true;", 1);
    boolean("2 < 3;", 1);
    boolean("3 <= 3;", 1);
    boolean("3 > 2;", 1);
    boolean("2 >= 3;", 0);
    boolean("NaN === NaN;", 0);
    boolean("-0 === 0;", 1);
    kind("null;", SB_SCRIPT_NULL);
    kind("undefined;", SB_SCRIPT_UNDEFINED);
    sb_script_result value = run("NaN;", SB_SCRIPT_OK);
    assert(value.kind == SB_SCRIPT_NUMBER && isnan(value.number));
    value = run("Infinity;", SB_SCRIPT_OK);
    assert(value.kind == SB_SCRIPT_NUMBER && isinf(value.number) && value.number > 0);
    value = run("1 / 0;", SB_SCRIPT_OK);
    assert(value.kind == SB_SCRIPT_NUMBER && isinf(value.number) && value.number > 0);
    value = run("0 / 0;", SB_SCRIPT_OK);
    assert(value.kind == SB_SCRIPT_NUMBER && isnan(value.number));
    error_at("let a = b; let b = 1;", SB_SCRIPT_REFERENCE, 8);
    error_at("const a = 2; a = 3;", SB_SCRIPT_TYPE, 13);
    error_at("const a = 1; a = unknown;", SB_SCRIPT_REFERENCE, 17);
    error_at("unknown; let a; let a;", SB_SCRIPT_SYNTAX, 20);
    error_at("let a = 1", SB_SCRIPT_SYNTAX, 9);
    error_at("1", SB_SCRIPT_SYNTAX, 1);
    error_at("1; @;", SB_SCRIPT_SYNTAX, 3);
    error_at("let a = ; @", SB_SCRIPT_SYNTAX, 8);
    error_at("let a; let a; @", SB_SCRIPT_SYNTAX, 11);
    error_at("1; /* unterminated", SB_SCRIPT_SYNTAX, 3);
    error_at("eval = 1;", SB_SCRIPT_SYNTAX, 0);
    error_at("arguments = 1;", SB_SCRIPT_SYNTAX, 0);
    error_at("let eval;", SB_SCRIPT_SYNTAX, 4);
    error_at("const arguments = 1;", SB_SCRIPT_SYNTAX, 6);
    error_at("missing;", SB_SCRIPT_REFERENCE, 0);
    error_at("let a; a = missing;", SB_SCRIPT_REFERENCE, 11);
    const char *bad[] = {"1++2;", "const x;", "x = 1;",
                         "let x = 1", "let f = function named(){};",
                         "let x = ;", "1 == 1;", "9007199254740992;",
                         "let café = 1;", "/* unclosed", "let let = 1;"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        sb_script_status expected = !strcmp(bad[i], "x = 1;") ? SB_SCRIPT_REFERENCE : SB_SCRIPT_SYNTAX;
        (void)run(bad[i], expected);
    }
    (void)run("let once = 1; once;", SB_SCRIPT_OK);
    (void)run("once;", SB_SCRIPT_REFERENCE);
    for (int i = 0; i < 20; ++i) number("let once = 7; once;", 7);

    sb_script_result result;
    assert(sb_script_run(NULL, 0, NULL, &result) == SB_SCRIPT_OK);
    assert(sb_script_run(NULL, 1, NULL, &result) == SB_SCRIPT_INVALID);
    assert(sb_script_run("1;", 2, NULL, NULL) == SB_SCRIPT_INVALID);
    const char embedded[] = {'1', ';', '\0', '2', ';'};
    assert(sb_script_run(embedded, sizeof embedded, NULL, &result) == SB_SCRIPT_SYNTAX);
    sb_script_options opts = sb_script_defaults();
    opts.source_bytes = 2; limited("123;", opts);
    opts = sb_script_defaults(); opts.tokens = 1; limited("1 + 2;", opts);
    opts = sb_script_defaults(); opts.bindings = 1; limited("let a; let b;", opts);
    opts = sb_script_defaults(); opts.depth = 2; limited("((((1))));", opts);
    opts = sb_script_defaults(); opts.memory_bytes = 1; limited("let a = 1; a;", opts);
    opts = sb_script_defaults(); opts.steps = 0; limited("1 + 2;", opts);
    unsigned polls = 0;
    opts = sb_script_defaults(); opts.cancelled = cancel; opts.context = &polls;
    assert(sb_script_run("1 + 2;", 6, &opts, &result) == SB_SCRIPT_CANCELLED && polls > 0);
    number("7 * 6;", 42);
    budget_boundaries();
    control_flow();
    short_circuit();
    logical_assignments();
    literal_property_names();
    object_shorthand();
    computed_updates();
    computed_properties();
    declaration_lists();
    comma_operator();
    decimal_literals();
    numeric_separators();
    prefixed_integers();
    bitwise_operators();
    exponentiation();
    do_while_loop();
    classic_for();
    loop_control();
    functions();
    strings();
    compound_assignments();
    objects();
    explicit_throw();
    runtime_errors();
    puts("script interpreter tests passed");
    return 0;
}
