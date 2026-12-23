// Optional differential check using fixed or seeded programs.
// Usage: node tests/compare_script.mjs path/to/sb-script [--generated]
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { Script, createContext } from 'node:vm';

if (process.argv.length < 3 || process.argv.length > 4 ||
    (process.argv.length === 4 && process.argv[3] !== '--generated')) {
    console.error('usage: node tests/compare_script.mjs PATH_TO_SB_SCRIPT [--generated]');
    process.exit(2);
}
const runner = resolve(process.argv[2]);
const programs = [];
const values = ['0', '-0', '1', '-1', '2', '3', '17', '9007199254740991',
                'true', 'false', 'null', 'undefined', 'NaN', 'Infinity', '-Infinity'];
const operators = ['+', '-', '*', '/', '%', '===', '!==', '<', '<=', '>', '>='];
for (let i = 0; i < values.length; i++) {
    for (let j = 0; j < operators.length; j++) {
        const right = values[(i * 7 + j * 3) % values.length];
        programs.push(`(${values[i]}) ${operators[j]} (${right});`);
    }
}
// Fixed compound-member cases exercise old-value capture, signed zero, and
// dead branches without changing the seeded generator below.
for (const op of ['+=', '-=', '*=', '/=', '%=']) {
    programs.push(`let o={x:8}; o.x ${op} (o.x=2); o.x;`);
    programs.push(`let o={x:-0}; o.x ${op} 2; o.x;`);
    programs.push(`let o={x:8}; false && (o.x ${op} missing); o.x;`);
}
// Logical assignment reads the reference once and only writes on the taken path.
for (const op of ['&&=', '||=', '??=']) {
    for (const value of ['0', '1', 'null', 'undefined', "''", "'x'", 'NaN']) {
        programs.push(`let x=${value}; let n=0; let y=(x ${op} (n=7)); n*100+(y===x);`);
        programs.push(`let o={x:${value}}; let n=0; function get(){n++; return o;} let y=(get().x ${op} 7); n*100+(y===o.x);`);
    }
}
for (const base of ['-Infinity', '-2', '-1', '-0', '0', '1', '2', 'Infinity', 'NaN']) {
    for (const exponent of ['-Infinity', '-3', '-2', '-1', '-0', '0', '1', '2', '3', 'Infinity', 'NaN']) {
        programs.push(`(${base}) ** (${exponent});`);
    }
}
// Integer conversion, count masking, signed and zero-filling shifts.
for (const op of ['&', '|', '^', '<<', '>>', '>>>']) {
    for (const value of ['0', '-0', '1', '-1', '2147483648', '4294967295',
                         '4294967296', '9007199254740991', 'NaN', 'Infinity',
                         '-Infinity', 'null', 'undefined', 'true', "'7'", "'-3.9'"]) {
        for (const count of ['0', '1', '31', '32', '-1', 'NaN', "'3'"])
            programs.push(`(${value}) ${op} (${count});`);
    }
    programs.push(`let a={x:7}; let n=0; function get(){n++; return a;} get().x ${op}= 2; n*100+a.x;`);
}
for (const op of ['+=','-=','*=','/=','%=','**=','&=','|=','^=','<<=','>>=','>>>=','&&=','||=','??=']) {
    for (const initial of ['0', '2', 'null', "'4'"]) {
        programs.push(`let o={x:${initial}}; let n=0; function get(){n++;return o;} function key(){n+=10;return 'x';} let v=(get()[key()] ${op} 2); n*100+(v===o.x);`);
    }
}
programs.push(
    "let o={'name':7}; o.name;", 'let o={"name":8}; o["name"];',
    "let o={'a\\x62':3}; o.ab;",
    "let o={'🌙':4,'a\\0b':5,'\\uD800':6}; o['🌙']*100+o['a\\0b']*10+o['\\uD800'];",
    "let o={'':9}; o[''];", "let o={2:5}; o['2'];",
    'let o={0x10:7,0b10:8,0o7:9,1_0:6}; o[16]*1000+o[2]*100+o[7]*10+o[10];',
    "let o={0x10:1,16:2,'16':3}; o[16];",
    "let x=4; let o={x,'x':5,['x']:6,0b10:2}; o.x*10+o[2];",
    "let o={'x':1}; o.x=2; o['x']+=3; o.x;",
    "let n=0; let o={'a':(n=1),2:(n=n*10+2)}; n;",
    "let o={'x'};", 'let o={2};', 'let o={-1:2};',
);
programs.push(
    'let a=3; let o={a}; o.a;', 'let a=3,b=4; let o={a,b}; o.a*10+o.b;',
    'let a=3; let o={a,a:4}; o.a;', 'let a=3; let o={a:4,a}; o.a;',
    'let a=3; let o={first:1,a,last:2,}; o.first*100+o.a*10+o.last;',
    'let a=2; {let a=7; let o={a}; o.a;}',
    "let k='x'; let o={[k]:7}; o.x;",
    "let o={[0]:3,[true]:4,[null]:5}; o['0']*100+o['true']*10+o['null'];",
    "let o={['🌙']:7,['a\\0b']:8}; o['🌙']*10+o['a\\0b'];",
    "let a=3; let o={a,['a']:4}; o.a;", "let a=3; let o={['a']:4,a}; o.a;",
    "let n=0; let o={[(n=1,'x')]:(n=n*10+2),y:(n=n*10+3)}; n;",
    'let n=0; let o={[n++]:n,[n++]:n}; o[0]*10+o[1];',
    "let o={}; let k='x'; let p={[k]:(o.x=5),o}; p.x+p.o.x;",
    'let o={missing};', 'let o={x}; let x=1;', 'let o={x=1};',
    'let o={[1,2]:3};', "let o={['x']};",
);
programs.push(
    "let o={x:'4'}; let old=o['x']++; old*10+o.x;",
    "let o={x:4}; let value=++o['x']; value*10+o.x;",
    "let o={x:4}; let old=o['x']--; old*10+o.x;",
    "let o={x:4}; let value=--o['x']; value*10+o.x;",
    "let n=0; let o={x:2}; function get(){n++; return o;} function key(){n+=10; return 'x';} let v=get()[key()]++; n*100+o.x*10+v;",
    "let n=0; let o={x:2}; function get(){n++; return o;} function key(){n+=10; return 'x';} get()[key()] ||= (n=99); n*100+o.x;",
    "let a={x:2}; let b={x:3}; let old=a; a['x'] += (a=b).x; old.x*10+b.x;",
    "let o={}; o['🌙']=2; o['🌙']++; o['🌙'];",
    "let o={}; let k=0; o[k++]=3; o[0] += 2; k*10+o[0];",
    "let o={}; o['a\\0b']=2; ++o['a\\0b'];",
    "let o={x:2,y:3}; let k='x'; o[k]+=(k='y',5); o.x*10+o.y;",
    "let o={x:2,y:3}; let k='x'; o[k] ||= (k='y',5); o.x*10+o.y;",
    "let a={x:1},b={x:2}; (true?a:b)['x']++; a.x*10+b.x;",
    'let n=0; try{null[(n=1)]+=(n=2);}catch(e){} n;',
    "let o={x:1}; (0,o['x'])++;", "let o={x:1}; (true ? o['x'] : o['x'])++;",
    "let o={x:1}; (0,o)['x']++; o.x;",
);
programs.push(
    "let o={x:3}; o['x'];", "let o={}; o['x']=4; o.x;",
    "let o={x:1}; o['x']=4; o.x;", "let o={}; o.x=5; o['x'];",
    "let o={}; o['🌙']=7; o['🌙'];", "let o={}; o['\\uD800']=8; o['\\uD800'];",
    "let o={}; o['a\\0b']=9; o['a\\0b'];", "let o={}; o['']=6; o[''];",
    "let o={}; o[0]=3; o['0'];", "let o={}; o[-0]=4; o['0'];",
    "let o={}; o[true]=5; o['true'];", "let o={}; o[null]=6; o['null'];",
    "let o={}; o[undefined]=7; o['undefined'];", "let o={}; o['a'+'b']=8; o['ab'];",
    "let o={inner:{x:9}}; o['inner']['x'];",
    "let n=0; let a={x:1}; function get(){n++; return a;} function key(){n+=10; return 'x';} get()[key()]=7; n*100+a.x;",
    "let a={x:1}; let b={x:2}; let old=a; a['x']=(a=b).x; old.x*10+b.x;",
    "let o={}; let k=0; o[k++]=9; k*10+o['0'];",
    'let n=0; try{null[(n=1)]=(n=2);}catch(e){} n;',
    'let n=0; try{null[(n=1)];}catch(e){} n;',
    "let o={}; let x=(o['x']=8); x*10+o.x;", "let o={}; o[(1,'x')]=7; o.x;",
    "let o={}; o['missing'];", 'let o={}; o[];', "let o={}; o['x';",
);
programs.push(
    'let a=1,b=2,c=3; a*100+b*10+c;', 'const a=2,b=a+1; a*10+b;',
    'let a,b=3,c; a=1; c=2; a*100+b*10+c;', 'let a=(1,2), b=a+1; a*10+b;',
    'let a={x:1,y:2}, b=a.x+a.y; b;',
    'function f(a,b){return a*10+b;} let x=f(2,3), y=x+1; x+y;',
    'let f=function(){let a=1,b=2; return a+b;}, x=4; f()+x;',
    'let a=1,b=2; {let a=4,b=a+1; b;} a*10+b;',
    'let a=1; for(let i=0,j=(1,2);i<2;i++,j++){a+=j;} a;',
    'let a=b,b=1;', 'let x=x,y=1;', 'let a=1,b=a,c=c;',
    'let a=1,a=2;', 'const a=1,b;', 'let a=1,;', 'let a=1,b=;',
    'let a=1,b=2; const b=3;', 'const a=1,b=2; b=3;',
);
programs.push(
    '1, 2, 3;', 'let x=0; x=1, x+=2, x*2;',
    'let x=0; let y=(x=2,x+3); x*10+y;',
    'let x=0; if(x=1,x===1) x+=2; x;',
    'let i=0; while(i++, i<3) {} i;', 'let i=0; do {i++;} while(i++,i<4); i;',
    'function f(){return 1,2,3;} f();',
    'let x=0; try{throw (x=2,7);}catch(e){x+=e;} x;',
    'function f(a,b){return a*10+b;} f((1,2),3);',
    'function f(a,b){return a*10+b;} f(1,2);',
    'let o={a:(1,2),b:3}; o.a*10+o.b;',
    'let a={x:1}; (0,a).x++; a.x;', 'let a={x:1}; (0,a).x;',
    'let x=0; false && (x=1,x=2); x;',
    'let x=0; let y=(true ? (x=1,2) : 3); x*10+y;',
    'missing,1;', 'let o={x:1}; (0,o.x)++;', 'let x=1; (0,x)++;',
    'let x=1; (0,x)=2;', '1,;',
);
programs.push(
    '1_000_000;', '10_0 + 1_0;', '0xCA_FE;', '0X1_FF;', '0b10_10_01;',
    '0B0_1;', '0o12_34;', '0O0_7;', '9_007_199_254_740_991;',
    '0x1f_ffff_ffff_ffff;', '(0b1111_0000 & 0xff) >> 0b0_100;',
    'let x=1_0; x += 0o1_2; x;', "+'1_0';", "+'0x1_0';",
    '0_1;', '0_0;', '00_1;', '1_;', '1__2;', '1_a;',
    '0x_1;', '0x1_;', '0x1__2;', '0x1_g;', '0b_1;',
    '0b1_;', '0b1__0;', '0b1_2;', '0o_1;', '0o1_;', '0o1__2;', '0o1_8;',
);
programs.push(
    '0x0;', '0XfF;', '0b101010;', '0B111;', '0o755;', '0O17;', '0x0000002a;',
    '0x1fffffffffffff;', '0o377777777777777777;',
    '0b11111111111111111111111111111111111111111111111111111;',
    '-0x10;', '(0xff & 0b1010) | 0o20;', 'let x=0x80; x >>= 0b11; x;',
    "+'  0Xff  ';", "+'\\u00a00b101\\u2029';", "+'0O17';",
    "+'0x20000000000001';", "+'-0x10';", "+'+0b10';", "+'0o8';", "+'0x';", "+'0b1 0';",
    '0x;', '0b;', '0o;', '0b2;', '0b102;', '0o8;', '0o19;', '0xg;', '0x1g;', '0x1.0;',
    '0b_1;',
);
programs.push(
    '~0;', "~'2';", '~Infinity;', '4294967295 | 0;', '1 << 31;',
    '(-2147483648) >> 31;', '(-1) >>> 0;', '(-1) >>> 33;',
    '1 | 2 ^ 3 & 1;', '1 + 2 << 2;', '1 << 2 + 1;',
    '1 | 2 === 2;', '0 || 1 | 2;', '1 && 2 | 4;',
    'null ?? 1 | 2;', '0 ?? 1 | 2;', 'false && 1 | 2;',
    '1 | 2 && 0 ^ 3;', '1 + 2 << 1 < 7 & 3 ^ 1 | 4;',
    'let x=2; let y=3; x <<= y += 1; x*10+y;',
    'let x=7; x &= 2 | 4; x;',

    'let x=15; x &= 6; x |= 8; x ^= 3; x;',
    'let x=1; x <<= 31; x >>= 30; x >>>= 1; x;',
    'let a={x:7}; let b={x:2}; let old=a; a.x &= (a=b).x; old.x*10+b.x;',
    'const x=1; x |= 2;', 'missing <<= 1;', '~2 ** 2;', '1 >>>> 2;',
);
programs.push(
    '2 ** 3 ** 2;', '2 * 3 ** 2 + 1;', '2 ** -2;',
    '(-2) ** 3;', '(-2) ** 2;', 'let x=2; ++x ** 2;',
    'let x=2; x **= 3; x;', "let x='3'; x **= '2'; x;", "'2' ** '3';",
    'let a={x:2}; let n=0; function get(){n++; return a;} get().x **= 3; n*100+a.x;',
    'let a={x:2}; let b={x:3}; let old=a; a.x **= (a=b).x; old.x*10+b.x;',
    'NaN ** 0;', '1 / ((-0) ** 3);', '1 / ((-0) ** 2);',
    '1 / ((-Infinity) ** -3);', '(-2) ** (1/2);',
    '-2 ** 2;', '+2 ** 2;', '!2 ** 2;', '2 ** -2 ** 2;', '2 *** 3;',
    'const x=2; x **= 3;', 'missing **= 3;',
);
programs.push(
    'let i=0; do {i++;} while(false); i;',
    'let i=0; do {i++;} while(i<3); i;',
    'let i=0; let checks=0; do {i++; continue;} while((checks+=1)<3); checks*10+i;',
    'let i=0; let checks=0; do {i++; break;} while((checks+=1)<3); checks*10+i;',
    'let i=0; let s=0; do {i++; {let x=i; if(x===2) continue; s+=x;}} while(i<3); s;',
    'let i=0; let n=0; do {i++; do {n++; break;} while(true);} while(i<3); n;',
    'let i=0; let n=0; while(i<3){i++; do {n++; continue;} while(false);} n;',
    'let i=0; do {i++; if(i===2) continue; i;} while(i<3);',
    'do {7; break;} while(false);', '1; do {} while(false);',
    'let x=0; do {let x=9; continue;} while(x++<2); x;',
    'let x=0; do {if(x===0){x++; continue;} if(x===1){x++; continue;} break;} while(x<4); x;',
    'let x=0; do {for(let i=0;i<2;i++){if(i===0) continue; x++;} if(x===2) break;} while(true); x;',
    'function f(){do {return 9;} while(true);} f();',
    'let n=0; try{do {throw 3;} while(false);}catch(e){n=e;} n;',
    'do {}', 'do {} while false;', 'do {} while();',
    'do let x=1; while(false);', 'do {} while(false); continue;',
);
programs.push(
    'let x=0; let y=0; x ||= y ||= 4; x*10+y;',
    'const x=0; let n=0; x &&= (n=1); n;',
    'const x=1; let n=0; x ||= (n=1); n;',
    'const x=0; let n=0; x ??= (n=1); n;',
    'const x=0; let n=0; try{x ||= (n=3);}catch(e){} n;',
    'let a={x:0}; let b={x:9}; let old=a; a.x ||= (a=b).x; old.x*10+b.x;',
    'let n=0; try{missing ||= (n=1);}catch(e){} n;',
    'let n=0; try{let a=null; a.x ||= (n=1);}catch(e){} n;',
    'const x=1; x &&= 2;', 'const x=null; x ??= 2;',
    'let x=0; x ||= (1+);', '1 ||= 2;',
);
programs.push(
    'let sum=0; for(let i=0; i<5; i++){sum+=i;} sum;',
    'let i=0; let s=0; for(i=0; i<4; i++){if(i===2) continue; s+=i;} s*10+i;',
    'let i=0; for(;;){i++; if(i===3) break;} i;',
    'let sum=0; for(let i=0,j=1; i<3; i++,j++){sum+=j;} sum;',
    'let i=0; let j=0; for(i=0,j=0; i<3; i++,j+=2) {} j;',
    'let s=0; for(let i=0;i<3;i++){for(let j=0;j<3;j++){if(j===1) continue; s+=1;}} s;',
    'let i=8; for(let i=0;i<2;i++){} i;', 'for(const n=3;;){n; break;}',
    'let i=0; for(;i<3;i++) {i;}', '1; for(;false;) 2;',
    'for(let i=i;false;){}', 'for(let i=0;i<1;i++){} i;',
    'for(const i=0;;i++){continue;}', 'for(const i;;){}',
    'for(let i=0,i=1;;){}', 'for(let i=0;i<3;i++) let x=1;',
    'let x=0; for(let a=b,b=1;false;){}',
    'let x=0; for(let i=0;i<3;i++){if(i===1) continue; x+=i;} x;',
    'let n=0; for(let i=0;i<2;i++){while(true){n++; break;}} n;',
    'let n=0; while(n<3){for(let j=0;j<2;j++){n++; break;}} n;',
    'let x=0; try {for(let i=0;i<2;i++){throw i;}} catch(e) {x=e;} x;',
    'let i=0; for(;i++,i<3;) {} i;',
    'let i=0; for(;i<3;i++) {i; if(i===1) continue;}',

    'let x=1; let y=x++; x*10+y;', 'let x=1; let y=++x; x*10+y;',
    'let x=2; let y=x--; x*10+y;', 'let x=2; let y=--x; x*10+y;',
    "let x='4'; let y=x++; x*10+y;", 'let x=null; ++x + 2;',
    'let x=-0; 1 / x++;', 'let x=undefined; x++; x;',
    'let a={x:2}; let n=0; function get(){n=n+1; return a;} let y=get().x++; n*100+a.x*10+y;',
    'let a={x:2}; ++(a.x);', 'let x=0; false && x++; x;',
    'const x=1; x++;', 'missing++;', 'let x; { x++; let x; }',
    'let x=null; x.y++;', 'let x=1; x\n++;', 'let x=1; (x+1)++;',
    'let x=1; ++(x++);', 'let x=1; (x && x)++;',
    'let x={y:1}; (true && x.y)++;',
    'let o={x:1}; (false && o.x)++;', 'let o={x:1}; ++(true ? o.x : o.x);',
    'let a={x:2}; let b={x:7}; (true ? a : b).x++; a.x;',
    'let n=0; try { missing++; } catch(e) { n=1; } n;',
    'let n=0; const x=2; try { ++x; } catch(e) { n=1; } n;',
    'let x=2; x/* comment */++; x;', 'let x=1; x/*\n*/++;',
    '', ';', ';;;', 'let uninitialized;', 'const initial = 3;', '/* comment only */',
    'const minutes = 12; let total = minutes * 2; total = total + 3; total;',
    'let x; x;', '3; let x = 2;', 'let x = 1; let y; y = x = 9; x + y;',
    'let x = null; x = !x; x;', 'let x = 4; let y = -x; (x + y) * -1;',
    'let x = 1; let y = x + 1; x = y * 3; x - y;',
    'let x=20; x+=4; x-=3; x*=2; x/=3; x%=5; x;',
    'let x=2; let y=3; x += y *= 4; x*10+y;',
    'let x=2; x += (x=7); x;',
    "let x='count '; x += 3; x;",
    'let a={x:2}; let b={x:10}; let n=0; function get(){n=n+1; return a;} get().x += (a=b).x; n*100+b.x;',
    'let a={x:2}; let b={x:10}; let old=a; a.x += (a=b).x; old.x*100+b.x;',
    'let o={x:2}; o.x += (o.x=7); o.x;',
    'let n=0; try { missing += (n=1); } catch(e) {} n;',
    'let n=0; let o=null; try { o.x += (n=1); } catch(e) {} n;',
    'let n=0; const x=1; try { x += (n=2); } catch(e) {} n;',
    'let n=0; try { x += (n=1); let x=2; } catch(e) {} n;',
    'missing += 1;', 'const x=1; x += 2;', '1 += 1;',
    '1 - 2 - 3;', '1 + +2;', '-0;', '1 / -0;', '-1 / -0;', '0 / 0;',
    'let a = b; let b = 1;', 'missing;', 'let a; a = missing;',
    'const a = 2; a = 3;', 'const a = 1; a = missing;',
    'unknown; let a; let a;', 'const a;', '1++2;',
    '{}', '{ 3; }', '2; {}', 'let x = 1; { let x = 2; x; } x;',
    'let x = 1; { const x = 2; { let x = 3; x; } x; }',
    'let x = 4; { x = 5; } x;', 'let x = 1; { x; let x = 2; }',
    '{ let x = 1; } x;', '{ let x; let x; }',
    'if (true) 1; else 2;', 'if (false) 1; else 2;',
    'if (false) 1;', '1; if (false) 2;',
    'if (true) { if (false) 1; else 2; } else 3;',
    'if (false) { let x = 1; x; } else { let x = 4; x; }',
    'if (true) let x = 1;', 'if (false) 1; else const x = 2;',
    'while (false) 3;', '3; while (false) 4;',
    'let i = 0; while (i < 3) { i = i + 1; i; }',
    'let i = 0; let sum = 0; while (i < 4) { let n = i; sum = sum + n; i = i + 1; } sum;',
    'let i = 0; while (i < 3) { const x = i; i = i + 1; x; }',
    'let i = 0; while (i < 3) { i = i + 1; if (i === 2) { 99; } else { i; } }',
    'while (false) let x = 1;',
    'while (false) const x = 1;',
    'let i=2; while ((i=i-1) >= 0) {if (i===1) 7;}',
    'let i=2; while ((i=i-1) >= 0) { i; }',
    'let i=0; let total=0; while (i<3) { let j=0; while (j<2) { total=total+i+j; j=j+1; } i=i+1; } total;',
    'true ? 4 : 9;', 'false ? 4 : 9;', '0 ? 4 : 9;',
    '1 + 2 > 2 ? 3 + 4 : 5;', 'true ? false ? 1 : 2 : 3;',
    'false ? 1 : true ? 2 : 3;', 'true ? 1 : missing;', 'false ? missing : 2;',
    'let x=0; true ? x=1 : x=2; x;', 'let x=0; false ? x=1 : x=2; x;',
    'let x=0; let y=0; x = true ? y=3 : y=4; x+y;',
    '0 && missing;', '1 || missing;', 'null ?? 7;', 'undefined ?? 8;',
    '0 ?? missing;', 'false ?? missing;', 'NaN ?? missing;',
    'let x=0; false && (x=1); x;', 'let x=0; true || (x=1); x;',
    'let x=0; null ?? (x=2); x;', 'let x=0; 4 ?? (x=2); x;',
    'let x=0; true && (x=3); x;', 'let x=0; false || (x=4); x;',
    'false || true && 5;', '1 + 2 && 4 + 5;',
    'false || true ? 6 : 7;', 'true ? 0 || 8 : 9;',
    '(null ?? false) || 3;', 'null ?? (false || 3);',
    '(null ?? true) && 4;', 'null ?? (true && 4);',
    '(false || null) ?? 5;', 'false || (null ?? 5);',
    '(true && null) ?? 6;', 'true && (null ?? 6);',
    'null ?? false || 1;', 'false || null ?? 1;',
    'null ?? true && 1;', 'true && null ?? 1;',
    'let i=0; let sum=0; while (i<6 && sum<5) { sum=sum+i; i=i+1; } sum;',
    'while(true){1;break;}', 'while(true){1;if(true)break;}',
    'let i=0; while(i<3){i=i+1; i; continue;}',
    'let i=0; let sum=0; while(i<4){i=i+1; if(i===2) continue; sum=sum+i;} sum;',
    'let i=0; let n=0; while(i<3){i=i+1; while(true){n=n+1; break;}} n;',
    'let i=0; let n=0; while(i<2){i=i+1; let j=0; while(j<3){j=j+1; if(j===2) continue; n=n+1;}} n;',
    'break;', 'continue;', 'if (false) break;', 'if (false) continue;',
    'double(6); function double(x) { return x*2; }',
    'function f(x) { x+1; } f(3);',
    'function f(a,b) { return b; } f(3);',
    'function f(x) { return x; } let n=0; f(n=n+1,n=n+1); n;',
    'let x=1; function read() { return x; } {let x=9; read();}',
    'function sum(n) { let a=n; if (n<=0) return 0; return a+sum(n-1); } sum(10);',
    'function f(x) { return x*2; } let g=f; g(8);',
    'function f(x) { return x+1; } let g=f; f=0; g(5);',
    'let count=0; function bump(n) { count=count+n; return count; } bump(2); bump(3);',
    'function f(x) { if (x) return 3; else return 5; } f(0)+f(1);',
    'function f(x) { {let x=4; x=x+1;} return x; } f(9);',
    'function f(x) { return; } f(8);',
    'function f() { return 1; 2; } f();',
    'function f(x) { let x=0; return x; } f(1);',
    'function f(a,a) { return a; } f(1,2);',
    'let f=0; f(missing);', 'let f=0; f(42);',
    'function f() { return missing; } f();',
    'function f() { const x=1; x=2; } f();',
    'function f() { return a; let a=1; } f();',
    'return 3;',
    'function twice(x) { return x*2; } function apply(f,n) { return f(n); } apply(twice,7);',
    'function first() { return 11; } function get() { return first; } get()();',
    'function f() { return 1; } let a=f; a===f;',
    'function f() { return 1; } function g() { return 1; } f===g;',
    'function f(x) { return x; } let old=f; f(f=0);',
    'function f() { return 1; } function f() { return 2; } f();',
    'function even(n) { if(n===0) return true; return odd(n-1); } function odd(n) { if(n===0) return false; return even(n-1); } even(8);',
    'function one() { return 1; } function two() { return 2; } let f=one; let n=0; while(n<3) { n=n+f(); f=two; } n;',
    'let n=0; function bump() { n=n+1; return n; } false && bump(); true || bump(); n;',
    'function read() { return later; } read(); let later=1;',
    '3; let result=twice(4); function twice(x) { return x*2; }',
    'function find(n) { let i=0; while(i<n) { { let value=i*2; if(i===3) return value; } i=i+1; } return -1; } find(8);',
    'function count() { let i=0; let total=0; while(i<2) { i=i+1; let j=0; while(j<3) { j=j+1; { let x=j; if(x===2) continue; total=total+x; } } } return total; } count();',
    'function f() { let i=0; while(i<2) { i=i+1; if(i===2) x; let x=i; } return i; } f();',
    '"";', '"night";', '"étoile";', '"😀";', '"\\u0000\\ud800";',
    '"a\\"b\\\\c";', '"e\\u0301".length;', '"😀".length;',
    '!"";', '!"0";', '"night" === "night";', '"night" !== "Night";',
    '"apple" < "pear";', '"10" < "2";', '"\\ud800" < "\\ue000";',
    '"count: " + 3;', '"x" + true;', '"x" + false;',
    '"x" + null;', '"x" + undefined;', '"x" + NaN;', '"x" + Infinity;',
    '3 + "x";', '"x" + -0;', '"x" + 9007199254740991;',
    'let a="sky"; let b=a; a="cloud"; b;',
    'function report(n) { let text="clear: "; return text+n; } report(3);',
    'function keep(x) { let before=x; x=x+"!"; return before; } keep("safe");',
    'let i=0; let s=""; while(i<4) { s=s+"*"; i=i+1; } s;',
    'let s="é"; function read() { return s; } s="☀"; read();',
    '\uFEFFlet x=2; x;', 'let\u00a0x=3; x;',
    '1;\u20282;', '1;\u20292;', '// comment\u2028 7;', '// comment\u2029 8;',
    '"north\\\r\nsouth";', '"\\x41\\u{1f600}";',
    'let s="old"; while(true) { {let t="kept"; s=t; break;} } s;',
    'let i=0; let s=""; while(i<2) { i=i+1; {let t="x"; s=s+t; continue;} } s;',
    'function f(n) { {let s="clear"; if(n) return s;} return "cloud"; } f(1);',
    'let s="before"; function f() { s="global"; return "local"; } let t=f(); s+t;',
    '"2" < 10;', '"2" === 2;', '"0" >= false;', 'null < "1";',
    'let i=0; let s="same"; while(i<3) { s=s; i=i+1; } s;',
    '+"";', '+"  \u00a0";', '+"42";', '+"+42";', '+"-42";',
    '-"42";', '-"-42";', '+"-0";', '-"0";', '-"-0";',
    '+"bad";', '+"1x";', '+"+";', '+"\\u0000";',
    '+"Infinity";', '+"-Infinity";', '+"+Infinity";',
    '+"1.25";', '+".5";', '+"5.";', '+"1e3";', '+"-2.5e-2";',
    '+"0x10";', '+"0b101";', '+"0o17";', '+"-0x10";',
    '"7" - 2;', '10 - "3";', '"6" * 7;', '8 / "2";',
    '"bad" - 1;', '"0" / -1;', '"\\u0000" * 2;',
    '"2" < 10;', '10 > "2";', '" 3 " <= 3;', '3 >= "3";',
    '"bad" < 1;', '1 > "bad";', '"Infinity" > 4;',
    '"0x10" === 16;', '"0x10" >= 16;', '".5" < 1;',
    'let o={}; o.missing;', 'let o={count:3}; o.count;',
    'let o={x:1,x:2,}; o.x;', 'let o={first:1,second:2,}; o.first+o.second;',
    'let o={x:1}; o.x=4; o.x;', 'let o={}; o.x=2; o.y=3; o.x+o.y;',
    'let o={inner:{value:7}}; o.inner.value;',
    'let o={inner:{value:7}}; o.inner.value=9; o.inner.value;',
    'let a={}; let b=a; b.x=3; a.x;', 'let a={}; let b={}; a===b;',
    'let a={}; let b=a; a===b;', 'let a={}; a.self=a; a.self===a;',
    'let a={}; let b={}; a.next=b; b.next=a; a.next.next===a;',
    'function twice(n){return n*2;} let o={call:twice}; o.call(6);',
    'function make(){return {value:4};} let o=make(); o.value;',
    'function f(n){return n+1;} function get(){return f;} let o={fn:get}; o.fn()(3);',
    'let n=0; let o={a:n=n+1,b:n=n+1}; o.a*10+o.b;',
    'let a={x:0}; let b={x:0}; let o=a; function swap(){o=b; return 4;} o.x=swap(); a.x+b.x;',
    'let o={length:5}; o.length;', '"sky".length;',
    'let o={}; o.missing.value;', 'null.value;', 'undefined.value;',
    'let n=0; let o=null; o.x=(n=n+1);',
    'let o={}; o.x=missing;', 'let x=3; x.value=4;',
    `let entry={title:'Night',count:2}; let alias=entry; alias.count=alias.count+1; entry.title+' '+entry.count;`,
    'let x={a:1,a:2}; x.a;', 'let x={}; x.self=x; x.self===x;',
    'let x={}; x.missing;', 'let a={}; let b=a; a.x=(a={}); b.x===a;',
    'null.x=missing;', 'null.x;',
    'try { throw 7; } catch (e) { e; }',
    'try { 3; } catch (e) { 4; }', '1; try {} catch (e) {}',
    'try { throw "night"; } catch (e) { e+" sky"; }',
    'try { throw {value:3}; } catch (e) { e.value; }',
    'try { try { throw 2; } catch (inner) { throw inner+3; } } catch (outer) { outer; }',
    'function fail() { throw "cloud"; } function call() { return fail(); } try { call(); } catch (e) { e; }',
    'function f() { try { throw 2; } catch (e) { return e+1; } } f();',
    'let x=1; try { throw 3; } catch (x) { x=x+1; } x;',
    'let i=0; let sum=0; while(i<3) { i=i+1; try { throw i; } catch (e) { sum=sum+e; } } sum;',
    'let i=0; while(i<3) { i=i+1; try { throw i; } catch (e) { if(e===2) break; } } i;',
    'let i=0; let n=0; while(i<3) { i=i+1; try { throw i; } catch (e) { if(e===2) continue; n=n+e; } } n;',
    'try { throw 1; } catch (e) { let e; }', 'throw\n1;', 'try { throw ; } catch (e) {}',
    'try { missing; } catch(e) { e.name; }',
    'try { x; let x; } catch(e) { e.name; }',
    'try { const x=0; x=1; } catch(e) { e.name; }',
    'function f(){return null.x;} try { 2+f(); } catch(e) { e.name; }',
    'try { null.x=missing; } catch(e) { e.name; }',
    'try { (1)(missing); } catch(e) { e.name; }',
    'try { try { null.x; } catch(e) { throw e; } } catch(outer) { outer.name; }',
    'let first; try { missing; } catch(e) { first=e; } try { missing; } catch(e) { first===e; }',
    'try { undefined.x; } catch(e) { e.name; }',
    'try { null.x=3; } catch(e) { e.name; }',
    'try { let n=3; n.x=4; } catch(e) { e.name; }',
    'try { let f=1; f(); } catch(e) { e.name; }',
    'try { missing; } catch(e) { e.message.length>0; }',
    'try { null.x; } catch(e) { e.message.length>0; }',
    'let saved; try { missing; } catch(e) { saved=e; } try { throw saved; } catch(e) { e===saved; }',
    'try { let value=value; } catch(e) { e.name; }'
);

// Deterministic unary samples do not change the seeded generator sequence.
for (const value of [...values, '"text"', '""', '{}']) {
    programs.push(`typeof (${value});`, `void (${value});`);
}
programs.push(
    'typeof missing;', 'typeof (missing);', 'typeof (((missing)));',
    'void missing;', 'typeof missing.value;', 'typeof missing();',
    'try { typeof x; let x=1; } catch(e) { e.name; }',
    'try { typeof (x); let x=1; } catch(e) { e.name; }',
    'let x=1; { try { typeof x; let x=2; } catch(e) { e.name; } }',
    'let x=1; { let x="night"; typeof x; }',
    'function f(){return 4;} typeof f;',
    'function f(){return 4;} typeof f();',
    'function f(){return 4;} void f;',
    'let n=0; function f(){n=n+1; return 7;} void f(); n;',
    'let n=0; typeof (n=n+1); n;', 'let n=0; void (n=n+1); n;',
    'let x=1; void (x=3); x;', 'typeof 1 + "!";',
    'typeof (1 + 2);', 'void 1 + 2;', '1 + void 2;',
    'typeof void 0;', 'void typeof 0;', 'typeof typeof 0;',
    'typeof (true ? 1 : "x");', 'false && void missing;',
    'try { void missing; } catch(e) { e.name; }',
    'try { typeof null.x; } catch(e) { e.name; }',
    'try { void null.x; } catch(e) { e.name; }',
    'try { let f=0; typeof f(); } catch(e) { e.name; }',
    'let x={value:1}; typeof x.value;', 'let x={value:1}; void (x.value=3); x.value;'
);

// Anonymous expressions evaluated at script scope, with function bodies
// exercising ordinary calls, globals and exception handling.
programs.push(
    'let f=function(x){return x*2;}; f(6);',
    '(function(x){return x+1;})(4);',
    '2+(function(){return 3;})()*4;',
    'function add(a,b){return a+b;} add(5,(function(){return 8;})());',
    'let x=2; let f=function(){return x;}; x=9; f();',
    'let f=function(){return 1;}; let alias=f; f=0; alias();',
    'let f=function(){return 1;}; let alias=f; f===alias;',
    'let f=function(){return 1;}; let g=function(){return 1;}; f===g;',
    'let i=0; let a={}; let b={}; function save(f){if(i===0) a.fn=f; else b.fn=f; i=i+1;} while(i<2) save(function(){return 1;}); a.fn!==b.fn;',
    'let sum=function(n){if(n<=0) return 0; return n+sum(n-1);}; sum(6);',
    'let f=function(n){return helper(n);}; function helper(n){return n+3;} f(5);',
    'let f=function(){try {throw 7;} catch(e) {return e+1;}}; f();',
    'let f=function(){try {missing;} catch(e) {return e.name;}}; f();',
    'let f=function(){return;}; f();',
    'let f=function(a,b){return b;}; f(1);',
    'let f=function(a){return a;}; let n=0; f(n=n+1,n=n+1); n;',
    'let f=function(){return 1;}; typeof f;',
    'let f=function(a,a){return a;}; f(1,2);',
    'let f=function(){break;};', 'let f=function(){continue;};',
    'let f=function(){return 1;', 'function () {return 1;}',
    'let f=function(a b){return a;};'
);

// Missing properties on boxed primitives and script functions.
programs.push(
    '"sky".missing;', '(3).missing;', 'true.missing;', 'false.missing;',
    'function f(a,b) {return a;} f.missing;',
    'function f(a,b) {return a;} f.length;',
    'let f=function(a,b,c){return a;}; f.length;',
    'try { "sky".missing.next; } catch(e) { e.name; }',
    'try { (3).missing.next; } catch(e) { e.name; }',
    'try { true.missing.next; } catch(e) { e.name; }',
    'function f(){} try { f.missing.next; } catch(e) { e.name; }'
);

// Keep the seed and call order stable so failures can be reproduced by case.
function generatedPrograms() {
    let seed = 0x7229;
    function choose(options) {
        seed ^= seed << 13;
        seed ^= seed >>> 17;
        seed ^= seed << 5;
        return options[(seed >>> 0) % options.length];
    }
    function expression(depth) {
        if (!depth) return choose([...values, 'x', 'y', 'z', 'i', 'x', 'y']);
        switch (choose([0, 1, 2, 3, 4, 5, 6, 7, 8, 9])) {
        case 0: return '(' + choose(['x', 'y', 'z']) + ' = ' + expression(depth - 1) + ')';
        case 1: return choose(['! ', '+ ', '- ']) + expression(depth - 1);
        case 2: return '(' + expression(depth - 1) + ')';
        case 3: return expression(0);
        case 4: return expression(depth - 1) + ' ? ' + expression(depth - 1) + ' : ' + expression(depth - 1);
        default:
            return expression(depth - 1) + ' ' + choose([...operators, '&&', '||', '??', '&&', '||', '??']) +
                ' ' + expression(depth - 1);
        }
    }
    const generated = [];
    for (let k = 0; k < 3000; k++) {
        const prefix = 'let x = ' + choose(values) + '; let y = ' + choose(values) +
            '; const z = ' + choose(values) + '; let i=0; ';
        let body = expression(4) + '; ';
        if (k % 2) {
            body = 'while (i < 5) { const p=x; i=i+1; if (i===2 && x) continue; ' +
                'if (i===4 && y) break; if (' + expression(3) + ') {let x=i; ' + body +
                '} else {y=p; ' + expression(2) + ';} } ';
        }
        generated.push(prefix + body + choose(['', 'x;', 'y;', expression(4) + ';']));
    }
    return generated;
}
if (process.argv[3] === '--generated') programs.splice(0, programs.length, ...generatedPrograms());

function reference(source) {
    try {
        return { value: new Script(`"use strict"; void 0; ${source}`).runInContext(createContext({}), { timeout: 1000 }) };
    } catch (error) {
        return { error: error.name };
    }
}
function decode(output) {
    const text = output.trimEnd();
    if (text === 'undefined') return undefined;
    if (text === 'null') return null;
    if (text === 'true') return true;
    if (text === 'false') return false;
    if (text.startsWith('string: ')) return JSON.parse(text.slice(8));
    if (text.startsWith('number: ')) {
        const number = text.slice(8);
        if (number === 'NaN') return NaN;
        if (number === 'Infinity') return Infinity;
        if (number === '-Infinity') return -Infinity;
        if (/^-?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$/.test(number)) return Number(number);
    }
    throw new Error(`unrecognized completion ${JSON.stringify(output)}`);
}
function describe(value) {
    if (typeof value === 'number' && Object.is(value, -0)) return '-0';
    return String(value);
}
const directory = mkdtempSync(join(tmpdir(), 'sb-script-compare-'));
let failures = 0;
try {
    const path = join(directory, 'case.js');
    for (let i = 0; i < programs.length; i++) {
        const source = programs[i];
        const expected = reference(source);
        writeFileSync(path, source);
        const actual = spawnSync(runner, [path], { encoding: 'utf8', timeout: 5000 });
        let mismatch = '';
        if (actual.error || actual.signal) mismatch = `runner failed: ${actual.error || actual.signal}`;
        else if (expected.error) {
            const match = /^(\w+Error) at byte \d+:/.exec(actual.stderr);
            if (actual.status !== 1 || !match || match[1] !== expected.error || actual.stdout !== '')
                mismatch = `expected ${expected.error}, got exit ${actual.status} ${JSON.stringify(actual.stderr)}`;
        } else if (actual.status !== 0 || actual.stderr !== '') {
            mismatch = `expected ${describe(expected.value)}, got exit ${actual.status} ${JSON.stringify(actual.stderr)}`;
        } else {
            try {
                const got = decode(actual.stdout);
                if (typeof got !== typeof expected.value || !Object.is(got, expected.value))
                    mismatch = `expected ${describe(expected.value)}, got ${describe(got)}`;
            } catch (error) { mismatch = error.message; }
        }
        if (mismatch) {
            failures++;
            if (failures <= 10) console.error(`case ${i + 1}: ${source}\n  ${mismatch}`);
        }
    }
} finally {
    rmSync(directory, { recursive: true, force: true });
}
console.log(`Compared ${programs.length} cases; ${failures} mismatches`);
if (failures) process.exitCode = 1;
