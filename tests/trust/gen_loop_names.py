#!/usr/bin/env python3
"""gen_loop_names.py <seed>: loops over lists that also have another name, a `&mut` made before the loop: what the loop goes over changes them by it,
or a round does before it leaves the loop or lets the name stand for another list. Lists of lists, pairs, and indices that come from a list, too.
rustc refuses about half of the programs. Each is one that prints what all lists are after every loop, also after a panic."""
import random,sys
r=random.Random(int(sys.argv[1])); c=r.choice
def ix(): return c(["i","i","p[i]","p[i]","(i + 1) % 4","p[p[i]]","k","j"])
def pl(): return c([f"h[{ix()}][{ix()}]",f"a[{ix()}]",f"h[p[i]][{ix()}]",f"z[{ix()}].0",f"z[{ix()}].1",f"b[{ix()}]"])
def st(d=0):
    q=r.randrange(12)
    if q<3: return f"{pl()} += {c([pl(),'1','x % 7'])};"
    if q<5: return f"{pl()} = {pl()} % 1000 + {r.randrange(5)};"
    if q==5: return f"let y = {pl()}; {pl()} = y; x = (x * 3 + y + {pl()}) % 100003;"
    if q==6: return f"p[{ix()}] = {c(['0','1','p[i]','(p[i] + 1) % 4','3'])};"
    if q==7 and d<2: return f"if {pl()} > {pl()} {{ {st(d+1)} }} else {{ {st(d+1)} }}"
    if q==8 and d<2: return f"if {pl()} > {r.randrange(9)} {{ {pl()} -= 1; j = p[j]; }}"
    if q==9: return f"o.push({pl()});" if d==0 else "x += 5;"
    if q==10: return "let q = p[i]; x += a[q] + a[p[i]]; j = q;"
    return f"x = (x ^ {pl()}) % 65537;"
def head(n):
    return c([f"for i in 0..{n} {{ @ }}",f"for i in 0..set(rp, {r.randrange(4)}, {n}) {{ @ }}",f"let mut i = 0; while i < {n} {{ @ i += 1; }}",f"let mut i = {n}; while i > 0 {{ i -= 1; @ }}",f"for i in shrink(ra, {n}) {{ @ }}",f"for i in (0..{n}).rev() {{ @ }}"])
fs=[]
for f in range(6):
    out=r.randrange(8)
    way={0:f"if i == {r.randrange(4)} {{ more(re, {r.choice([0, 3, 300])}); x += e[{r.choice(['i','k','j','e.len() - 1','4'])}] + e.len() as i64; e[k] += x; break; }}",
         1:f"more(re, {r.choice([1, 200])}); x += e[{r.choice(['i','k','j'])}] + e.len() as i64; e.push(x % 9); re = &mut other;",
         2:f"if i == {r.randrange(4)} {{ *re = vec![4; {r.choice([2, 90])}]; x += e[{r.choice(['i','k','j'])}]; return x; }}",3:"",
         4:f"if i == {r.randrange(4)} {{ more(re, {r.choice([1, 300])}); x += e[{r.choice(['i','k','j','4'])}] + e.len() as i64; o.push(x); {r.choice(['panic!()','stop(x)','unreachable!()'])}; }}",
         5:f"if i == {r.randrange(4)} {{ {r.choice(['more(es[0], 300)','es[0].push(7)','*es[0] = vec![2; 60]'])}; x += e[{r.choice(['i','k','j'])}] + e.len() as i64; e[k] = x; break; }}",
         6:f"if i == {r.randrange(4)} {{ {r.choice(['*at = 700','*at += 1','put(at, 3)','put(at, 9000)'])}; x += b[m]; b[m] = x; {r.choice(['break','return x'])}; }}",
         7:f"{r.choice(['*at = 2','put(at, 80)','*at += 1'])}; x += b[m]; at = &mut spare;"}[out]
    b=" ".join("{ "+st(1)+" }" if r.random()<.3 else st() for _ in range(r.randrange(1,6)))
    h=head("n"); pre="let mut es = vec![&mut *e]; " if out==5 else "let mut re = &mut *e; "
    pre+="let mut m = 0usize; let mut spare = 0usize; let mut at = &mut m; "
    pre+="let mut other = vec![0i64; 3]; let rp = &mut *p; let ra = &mut *a; "
    b=way+" "+b if r.random()<.5 else b+" "+way
    fs.append(f"fn f{f}(a: &mut Vec<i64>, b: &mut Vec<i64>, h: &mut Vec<Vec<i64>>, z: &mut Vec<(i64, i64)>, p: &mut Vec<usize>, o: &mut Vec<i64>, e: &mut Vec<i64>, n: usize, k: usize) -> i64 {{ let mut x = 1i64; let mut j = k; {pre}{h.replace('@',b)} x + j as i64 }}")
print("""use std::panic::{catch_unwind, AssertUnwindSafe};
fn set(p: &mut Vec<usize>, v: usize, n: usize) -> usize { let mut q = vec![v; 200]; for i in 0..4 { q[i] = (p[i] + v) % 4; } *p = q; n }
fn stop(x: i64) -> ! { panic!("{}", x) }
fn put(at: &mut usize, n: usize) { *at = n; }
fn more(e: &mut Vec<i64>, n: usize) { for i in 0..n { e.push(i as i64 % 5); } }
fn shrink(a: &mut Vec<i64>, n: usize) -> Vec<usize> { let mut q = vec![7i64; 300]; for i in 0..a.len() { q[i] = a[i]; } *a = q; if n == 5 { a.truncate(3); } (0..n).collect() }
"""+"\n".join(fs)+"""
fn main() { for n in [0usize, 3, 4, 5] { for k in 0..3usize { for w in 0..6 {
 let mut a = vec![5i64, 1, 4, 2]; let mut b = vec![1i64, 9, 3, 7, 2]; let mut h = vec![vec![1i64, 2, 3, 4], vec![5, 6, 7, 8], vec![9, 10, 11, 12], vec![0, 1, 0, 1]]; let mut z = vec![(1i64, 2i64), (3, 4), (5, 6), (7, 8)]; let mut p = vec![2usize, 0, 3, 1]; let mut o = vec![]; let mut e = vec![3i64, 1, 4, 1];
 let r = catch_unwind(AssertUnwindSafe(|| match w { """+" ".join(f"{i} => f{i}(&mut a, &mut b, &mut h, &mut z, &mut p, &mut o, &mut e, n, k)," for i in range(5))+""" _ => f5(&mut a, &mut b, &mut h, &mut z, &mut p, &mut o, &mut e, n, k) }));
 println!("{} {} {} {:?} {:?} {:?} {:?} {:?} {:?}", n, k, w, r.ok(), &a[..3], b, h, z, o); println!("{:?} {:?}", &p[..4], e); } } } }""")
