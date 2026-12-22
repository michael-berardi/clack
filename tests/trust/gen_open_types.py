#!/usr/bin/env python3
"""Containers whose type is not written, or only in part, compared with rustc: what rustc refuses for its types Clack must refuse; what
rustc accepts must compile, print the same and run clean under AddressSanitizer.

gen_open_types.py CLACK [first seed] [how many] [at a time]    prints each program that fails and leaves its source in the folder it names"""
import re,random,subprocess,os,sys,json,tempfile,collections,shutil
from concurrent.futures import ThreadPoolExecutor
C=os.path.abspath(sys.argv[1])
B=['u8','i64','String','f64']
def tys():
    t=[]
    for b in B: t+=[f'Vec<{b}>',f'Option<{b}>',f'Vec<Vec<{b}>>',f'Option<Vec<{b}>>',f'Vec<Option<{b}>>',f'Map<String,{b}>',f'Map<String,Vec<{b}>>',f'Result<{b},Vec<{b}>>',f'Result<Vec<{b}>,String>']
    return t
T=tys(); N={t:i for i,t in enumerate(T)}
def arg(t):
    d=0;a=t.index('<')+1;o=[];s=a
    for i in range(a,len(t)):
        if t[i]=='<': d+=1
        elif t[i]=='>':
            if d==0: o.append(t[s:i]); break
            d-=1
        elif t[i]==',' and d==0: o.append(t[s:i]); s=i+1
    return o
def val(t,r):
    if t=='u8': return f'{r.randint(1,255)}u8'
    if t=='i64': return f'{r.randint(1,99999)}i64'
    if t=='f64': return f'{r.randint(1,99)}.5'
    if t=='String': return 'String::from("%s")'%r.choice(['ab','xyz','q'])
    a=arg(t)
    if t[:3]=='Vec': return 'vec!['+', '.join(val(a[0],r) for _ in range(r.randint(3,5)))+']'
    if t[:3]=='Opt': return f'Some({val(a[0],r)})'
    if t[:3]=='Res': return f'Ok({val(a[0],r)})' if r.random()<.4 else f'Err({val(a[1],r)})'
    return f'mk{N[t]}()'
def show(t,x):
    if t in B: return f'print!("{{}} ", {x});'
    a=arg(t); y=x.strip('*&()')+'z'
    if t[:3]=='Vec': return f'print!("[ "); for {y} in {x} {{ {show(a[0],y)} }} print!("] ");'
    if t[:3]=='Opt': return f'match {x} {{ Some({y}) => {{ {show(a[0],y)} }}, None => {{ print!("none "); }} }}'
    if t[:3]=='Res': return f'match {x} {{ Ok({y}) => {{ print!("ok "); {show(a[0],y)} }}, Err({y}) => {{ print!("err "); {show(a[1],y)} }} }}'
    return f'print!("{{}} ", {x}.len()); match {x}.get("k") {{ Some({y}) => {{ {show(a[1],y)} }}, None => {{ print!("nokey "); }} }}'
def empty(t,r):
    a=arg(t)
    if t[:3]=='Vec': return r.choice(['Vec::new()','vec![]'])
    if t[:3]=='Map': return 'Map::new()'
    if t[:3]=='Opt': return 'None' if a[0][:3]!='Vec' or r.random()<.5 else 'Some(Vec::new())'
    return f'Ok({val(a[0],r)})' if r.random()<.5 else f'Err({val(a[1],r)})'
def hole(t,r):   # a part of the type left open
    b=[x for x in B if x in t][-1]; i=t.rindex(b)
    c=t[:i]+'_'+t[i+len(b):]
    if r.random()<.3: a=arg(t); c=t[:t.index('<')+1]+','.join('_' for _ in a)+'>'
    return c
def near(t,r):   # mostly the same kind of thing holding something else
    k=[x for x in T if x!=t and x.split('<')[0]==t.split('<')[0]]
    return r.choice(k) if r.random()<.85 else r.choice(T)
def prog(seed):
    r=random.Random(seed); used=set(); body=[]; vs=[]; n=0
    def fresh():
        nonlocal n; n+=1; return f'v{n}'
    wrong=r.random()<.5
    for _ in range(r.randint(1,2)):
        t=r.choice(T); v=fresh(); k=r.random()
        if k<.6: body.append(f'let mut {v} = {empty(t,r)};')
        elif k<.8: body.append(f'let mut {v}: {hole(t,r)} = {empty(t,r)};')
        else: body.append(f'let mut {v}: {hole(t,r)} = {val(t,r)};')
        vs.append((v,t))
    ops=r.randint(2,5); bad=r.randint(0,ops-1) if wrong else -1
    for i in range(ops):
        v,t=r.choice(vs); u=near(t,r) if i==bad else t; used.add(t); used.add(u); k=r.randint(0,11); a=arg(u); s=''
        if k==0: s=f'use{N[u]}(&{v});'
        elif k==1: s=f'take{N[u]}({v}.clone());'
        elif k==2: s=f'{v} = {val(u,r)};'
        elif k==3: w=fresh(); s=f'let {w}: {u} = {v}.clone(); use{N[u]}(&{w});'
        elif k==4: w=fresh(); s=f'let mut {w} = {v}.clone(); {w} = {val(u,r)}; use{N[u]}(&{w});'; 
        elif k==5: s=f'let s{i} = S{N[u]} {{ f: {v}.clone() }}; use{N[u]}(&s{i}.f);'
        elif k==6 and u[:3]=='Vec': s=f'{v}.push({val(a[0],r)});'
        elif k==6 and u[:3]=='Map': s=f'{v}.insert(String::from("k"), {val(a[1],r)});'
        elif k==7: s=f'change{N[u]}(&mut {v});'
        elif k==8: w=fresh(); s=f'let {w} = if yes() {{ {v}.clone() }} else {{ {val(u,r)} }}; use{N[u]}(&{w});'
        elif k==9: s=f'for q{i} in 0..2 {{ {v} = {val(u,r)}; }}'
        elif k==10: w=fresh(); s=f'let mut {w} = Vec::new(); {w}.push({v}.clone()); use{N[u]}(&{w}[0]);'
        else: s=f'let c{i} = ({v}.clone(), 1); use{N[u]}(&c{i}.0);'
        body.append(s)
    for v,t in vs: used.add(t); body.append(f'use{N[t]}(&{v}); println!("");')
    if r.random()<.35:   # what ? hands on
        e=r.choice([t for t in T if t[:3]=='Res']); g=e if not wrong or r.random()<.5 else near(e,r)
        if g[:3]!='Res': g=e
        used.add(e); used.add(g)
        qs=f'fn hand(r: {e}) -> {g} {{ let x = r?; Ok(x) }}\n'; body.append(f'use{N[g]}(&hand({val(e,r)})); println!("");')
    else: qs=''
    fs=''
    for t in sorted(used):
        i=N[t]
        if t[:3]=='Map': fs+=f'fn mk{i}() -> {t} {{ let mut m: {t} = Map::new(); m.insert(String::from("k"), {val(arg(t)[1],r)}); m }}\n'
        fs+=f'#[derive(Clone)]\nstruct S{i} {{ f: {t} }}\nfn use{i}(x: &{t}) {{ {show(t,"x")} }}\nfn take{i}(x: {t}) {{ use{i}(&x); }}\nfn change{i}(x: &mut {t}) {{ *x = {val(t,r)}; }}\n'
    return 'fn yes() -> bool { true }\n'+fs+qs+'fn main() {\n    '+'\n    '.join(body)+'\n}\n'
R='#![allow(warnings)]\ntype Map<K,V>=std::collections::BTreeMap<K,V>;\n'
tmp=tempfile.mkdtemp(prefix='clack-open-types.')
cc=tmp+'/cc'; open(cc,'w').write('#!/bin/sh\nexec cc -fsanitize=address -fno-omit-frame-pointer "$@"\n'); os.chmod(cc,0o755)
env={**os.environ,'CC':cc,'CLACK_CACHE_DIR':tmp+'/cache'}
def one(seed):
    p=prog(seed); f=f'{tmp}/{seed}'; open(f+'.cl','w').write(p.replace('#[derive(Clone)]\n','')); open(f+'.rs','w').write(R+p)
    a=subprocess.run(['rustc','--edition','2021','--error-format=json','-C','opt-level=0','-C','debuginfo=0','-o',f+'.r',f+'.rs'],capture_output=True,text=True)
    codes=[]; numbers=True   # Clack takes a number of another type where it keeps its value; rustc never does
    for l in a.stderr.splitlines():
        try: d=json.loads(l)
        except ValueError: continue
        if d.get('level')=='error' and d.get('code'): codes.append(d['code']['code'])
        if d.get('level')=='error' and d.get('code'): numbers&=any(re.match(r'expected `(u8|i64|f64)`, found `(u8|i64)`$',x.get('label') or '') for x in d['spans'])
    want=subprocess.run([f+'.r'],capture_output=True,text=True).stdout if a.returncode==0 else None
    try: b=subprocess.run([C,'run',f+'.cl'],capture_output=True,text=True,env=env,timeout=120)
    except subprocess.TimeoutExpired: return seed,'TIMEOUT','',codes
    first=next((l for l in (b.stderr+b.stdout).splitlines() if 'error' in l.lower()),'')
    if a.returncode==0: kind='same' if b.returncode==0 and b.stdout==want else ('REFUSED valid' if first.startswith('error[CL') else 'DIFFERENT')
    elif 'E0308' in codes or 'E0277' in codes or 'E0271' in codes: kind='both refuse' if first.startswith('error[CL') else 'number kept' if numbers and b.returncode==0 else ('C ERROR' if b.returncode and 'Sanitizer' not in b.stderr else 'ACCEPTED wrong type')
    else: kind='other '+','.join(sorted(set(codes)))+(' san' if 'Sanitizer' in b.stderr else '')
    for x in ('.r',):
        try: os.unlink(f+x)
        except OSError: pass
    return seed,kind,first[:150],codes
given=[int(x) for x in sys.argv[2:]]; a,n,jobs=(given+[1,60,4][len(given):])[:3]; cnt=collections.Counter(); bad=0
with ThreadPoolExecutor(jobs) as ex:
    for s,k,f,c in ex.map(one,range(a,a+n)):
        cnt[k]+=1
        if k in('same','both refuse','number kept') or (k.startswith('other') and 'san' not in k): os.unlink(f'{tmp}/{s}.cl'); os.unlink(f'{tmp}/{s}.rs'); continue
        bad+=1; print('FAIL',f'{tmp}/{s}.cl',k,f,c,flush=True)
print(dict(cnt))
if bad: sys.exit(1)
shutil.rmtree(tmp)
