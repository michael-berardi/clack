"""`clack check` after random edits, against a check of everything: whether there is a fault must be the same each time, and that a
fault is in a file the full check names too. With EXACT=1, each word of each diagnostic.
edits.py CLACK FOLDER SEED COUNT WORK [the project, within FOLDER]     ONLY=dir: edits only files below that"""
import sys,os,random,re,shutil,subprocess,json,time
clack,src,seed,count,work=sys.argv[1],os.path.abspath(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]),os.path.abspath(sys.argv[5])
sub=sys.argv[6] if len(sys.argv)>6 else '.'
r=random.Random(seed); shutil.rmtree(work,ignore_errors=True); os.makedirs(work)
tree=work+'/t'; shutil.copytree(src,tree,symlinks=True,ignore=shutil.ignore_patterns('build','target','.git','*.o')); proj=os.path.normpath(tree+'/'+sub)
def check(cache,extra=()):
    e=dict(os.environ,CLACK_CACHE_DIR=work+'/'+cache); t=time.time()
    p=subprocess.run([clack,'check','--json',*extra,proj],capture_output=True,text=True,env=e,timeout=900)
    try: d=json.loads(p.stdout) if p.stdout.strip() else None
    except Exception: d=p.stdout
    return p.returncode,d,p.stderr,time.time()-t
def norm(d): return json.dumps(d,sort_keys=True)
rc,d,err,_=check('a')
if rc: print('BASE FAILS',src,norm(d)[:400],err[:400]); sys.exit(2)
files=[os.path.join(a,f) for a,_,fs in os.walk(os.environ.get('ONLY') and tree+'/'+os.environ['ONLY'] or tree) for f in fs if f.endswith(('.clack','.rs','.cl'))]
files=[f for f in files if os.path.getsize(f)>40]
idents=[]
for f in files: idents+=re.findall(r'\b[A-Za-z_]\w*\b',open(f,errors='replace').read())
idents=list(set(idents))
TYPES=['i64','String','&str','bool','u8','usize','f64','Vec<u8>','Option<i64>','()']
def mutate(s):
    k=r.choice(['delline','dupline','swapident','type','num','nopub','noref','addref','nomut','renamefn','delitem','dupitem','retname','addstmt','param','swaplines','field','nouse','op','body','clone','moveuse'])
    lines=s.split('\n')
    def sub1(pat,rep):
        m=list(re.finditer(pat,s))
        if not m: return None
        m=r.choice(m); return s[:m.start()]+(rep(m) if callable(rep) else rep)+s[m.end():]
    if k=='delline': i=r.randrange(len(lines)); return k,'\n'.join(lines[:i]+lines[i+1:])
    if k=='dupline': i=r.randrange(len(lines)); return k,'\n'.join(lines[:i+1]+lines[i:])
    if k=='swaplines':
        if len(lines)<3: return k,None
        i=r.randrange(len(lines)-1); lines[i],lines[i+1]=lines[i+1],lines[i]; return k,'\n'.join(lines)
    if k=='swapident': return k,sub1(r'\b[A-Za-z_]\w*\b',lambda m:r.choice(idents))
    if k=='type': return k,sub1(r'(?<=: )(?:&?[A-Za-z_][\w<>]*)|(?<=-> )[A-Za-z_][\w<>]*',lambda m:r.choice(TYPES))
    if k=='num': return k,sub1(r'\b\d+\b',lambda m:str(r.choice([0,1,2,7,300,99999999999])))
    if k=='nopub': return k,sub1(r'\bpub ','')
    if k=='noref': return k,sub1(r'&(?=[a-z])','')
    if k=='addref': return k,sub1(r'(?<=\()(?=[a-z])','&')
    if k=='nomut': return k,sub1(r'\bmut ','')
    if k=='renamefn': return k,sub1(r'(?<=fn )[a-z_]\w*',lambda m:m[0]+'_q')
    if k in('delitem','dupitem'):
        m=list(re.finditer(r'(?m)^( *)(?:pub )?(?:fn|struct|enum|impl|trait|const|type)\b[^\n]*(?:\{\n(?:.*\n)*?\1\}\n|;\n)',s))
        if not m: return k,None
        m=r.choice(m); return k,s[:m.start()]+(m[0]*2 if k=='dupitem' else '')+s[m.end():]
    if k=='retname': return k,sub1(r'-> [^{;\n]+(?=\{)','')
    if k=='addstmt': return k,sub1(r'(?m)^( +)(?=let |return |if )',lambda m:m[1]+r.choice(['let zq = 1;\n','let zq: String = 1;\n','let zq = %s;\n'%r.choice(idents),'%s();\n'%r.choice(idents),'let zq = String::new(); drop(zq);\n','panic!("x");\n'])+m[1])
    if k=='param': return k,sub1(r'(?<=fn )(\w+)\(',lambda m:m[1]+'(zq: i64, ')
    if k=='field': return k,sub1(r'(?m)^( +)(?:pub )?\w+: [^=\n(){]+,\n','')
    if k=='nouse': return k,sub1(r'(?m)^ *(?:pub )?use [^;]+;\n','')
    if k=='moveuse': return k,sub1(r'(?m)^use [^;]+;\n',lambda m:m[0].replace('use ','pub use ',1))
    if k=='op': return k,sub1(r' (?:\+|-|\*|<|>|==|&&|\|\|) ',lambda m:r.choice([' + ',' - ',' < ',' == ',' && ',' || ']))
    if k=='body': return k,sub1(r'\{ [^{}\n]+ \}',lambda m:r.choice(['{ }','{ loop {} }','{ 0 }','{ return; }']))
    if k=='clone': return k,sub1(r'\.(?:clone|to_string|unwrap|as_str|to_owned|iter|into_iter)\(\)',lambda m:r.choice(['','.clone()','.unwrap()','.as_str()']))
good=bad=wrong=worded=0; tf=tq=0.; kinds={}
for n in range(count):
    f=r.choice(files); s=open(f,errors='surrogateescape').read(); k,t=mutate(s)
    if not t or t==s: continue
    open(f,'w',errors='surrogateescape').write(t)
    try: a=check('a',('-v',)); how='part' if re.search(r'checked \d+ of',a[2]) else 'all' if 'checked all' in a[2] else 'other'; kinds[how]=kinds.get(how,0)+1; b=check('b',('--no-cache',))
    except subprocess.TimeoutExpired: print('TIMEOUT',n,k,f); open(f,'w',errors='surrogateescape').write(s); continue
    tq+=a[3]; tf+=b[3]
    where=lambda d:{x['file'] for x in d['diagnostics']} if isinstance(d,dict) else set()
    same=norm(a[1])==norm(b[1]); worded+=not same
    if a[0]!=b[0] or (not same and os.environ.get('EXACT')) or (a[0] and not where(a[1])&where(b[1])):
        wrong+=1; w=work+'/wrong%d'%n; os.makedirs(w); open(w+'/before','w',errors='surrogateescape').write(s); open(w+'/after','w',errors='surrogateescape').write(t)
        open(w+'/say','w').write('%s %s\npart rc=%s %s %s\nall rc=%s %s %s\n'%(k,f,a[0],norm(a[1]),a[2],b[0],norm(b[1]),b[2]))
        print('WRONG',n,k,os.path.relpath(f,tree),a[0],b[0],norm(a[1])[:300],'|||',norm(b[1])[:300],flush=True)
    if b[0]==0: good+=1
    else: bad+=1
    if b[0] or r.random()<.5: open(f,'w',errors='surrogateescape').write(s)
print(kinds,'done %s seed %d: %d ok, %d with faults, %d told in other words, %d WRONG; part %.1fs all %.1fs'%(src,seed,good,bad,worded,wrong,tq,tf))
sys.exit(wrong>0 or not kinds.get('part'))
