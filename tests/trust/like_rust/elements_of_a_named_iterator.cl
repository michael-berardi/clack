#[derive(Clone, Copy, Debug)] struct Q { a: i32, b: i64 }
#[derive(Debug)] struct S { t: String }
fn main() {
    let a = ["x".to_string(), "y".to_string()]; let it = a.iter(); let mut last = &a[0]; for q in it { println!("{}", q); last = q; } println!("{last}");
    let b = [Q { a: 1, b: 2 }, Q { a: 3, b: 4 }]; let it = b.iter(); let mut l = &b[0]; for q in it { println!("{}", q.a); l = q; } println!("{:?}", l);
    let c = vec![S { t: "p".to_string() }]; let it = c.iter(); let mut l = None; for q in it { l = Some(q); } println!("{:?}", l);
    let mut d = vec![S { t: "p".to_string() }, S { t: "q".to_string() }]; for p in d.chunks_mut(1) { for q in p.iter() { println!("{}", q.t); } p[0].t.push('!'); } println!("{:?}", d);
    let e = [(1, "a"), (2, "b")]; let it = e.iter(); for q in it { println!("{:?}", q); } for (n, s) in e.iter() { println!("{n}{s}"); }
    let mut f = [Q { a: 1, b: 2 }]; for p in f.chunks_mut(1) { for q in p.iter() { println!("{}", q.b); } p[0].b = 7; } println!("{:?}", f);
    let g = [[1, 2], [3, 4]]; let it = g.iter(); for r in it { for x in r { print!("{x}"); } for x in r.iter() { print!("{x}"); } } println!();
    let h = [Some(1), None]; let it = h.iter(); for o in it { println!("{:?}", o); }
}
