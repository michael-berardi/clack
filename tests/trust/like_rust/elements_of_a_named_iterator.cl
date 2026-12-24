struct S { v: Vec<Vec<i64>> }
struct P { n: i64, s: String }
fn inner<'a>(x: &&'a P) -> &'a str { &x.s }
fn first(v: &Vec<Vec<i64>>) -> &i64 { let it = v.iter(); for x in it { return &x[0]; } panic!("none") }
struct Source<I> { items: I }
impl<I: Iterator<Item = String>> Source<I> { fn new(items: I) -> Self { Self { items } } fn one(&mut self) -> Option<String> { self.items.next() } }
fn main() {
    let v = vec![vec![10, 20], vec![30]]; let mut r = &v[0][0]; let it = v.iter(); for x in it { r = &x[0]; } println!("{} {}", r, first(&v));
    let a = [vec![1, 2], vec![3], vec![4]]; let mut r = &a[0]; for c in a.chunks(2) { for x in c.iter() { r = x; } } println!("{:?}", r);
    let mut r = &a[0]; for c in a.windows(2) { for x in c { r = x; } } println!("{:?}", r);
    let it = if v.len() > 1 { v.iter() } else { v[..1].iter() }; for x in it { print!("{:?} ", x); } println!();
    let s = S { v: vec![vec![1], vec![2]] }; let p = &s; let it = p.v.iter(); for x in it { print!("{:?} ", x); } println!();
    let l = &s.v; let mut r = &l[0]; for x in l.iter() { r = x; } println!("{:?}", r);
    let mut f = [0.5, 0.0, 1.0]; for (i, c) in f.chunks_mut(2).enumerate() { for x in c.iter() { print!("{} {} ", i, x); } c[0] = 1.5; } println!("{:?}", f);
    let q = vec![P { n: 1, s: "one".to_string() }]; let mut last = ""; for x in &q { last = inner(&x); } println!("{} {}", last, q[0].n);
    let w = vec!["a".to_string(), "b".to_string()]; let mut s = Source::new(w.into_iter()); println!("{:?} {:?} {:?}", s.one(), s.one(), s.one());
}
