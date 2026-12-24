// The name of a loop over references is a `&&T` in Rust: it can be kept as one, and refers to the place in the list.
mod m0 {
    pub fn run() { let v = vec![1i64, 2]; let w: Vec<&i64> = v.iter().collect(); let mut l: Vec<&&i64> = vec![]; for n in w.iter() { l.push(n); } println!("{} {}", l[0], l[1]); }
}
mod m1 {
    struct P { n: i32 }
    pub fn run() { let v = [P { n: 1 }, P { n: 5 }]; let w: Vec<&P> = v.iter().collect(); let mut best: Option<&&P> = None; for p in w.iter() { if best.map_or(true, |b| b.n < p.n) { best = Some(p); } } println!("{}", best.unwrap().n); let mut m: std::collections::HashMap<i32, &&P> = std::collections::HashMap::new(); for p in w.iter() { m.insert(p.n, p); } println!("{}", m[&5].n); }
}
mod m2 {
    pub fn run() { let v = vec![1i64, 2]; let w: Vec<&i64> = v.iter().collect(); for n in w.iter() { let k: &&i64 = n; println!("{} {}", k, **n + 1); } }
}
mod m3 {
    fn f<'a>(x: &'a &'a i64) -> &'a &'a i64 { x }
    pub fn run() { let v = vec![1i64, 2]; let w: Vec<&i64> = v.iter().collect(); for n in &w { println!("{}", f(n)); } if let Some(n) = w.first() { println!("{}", f(n)); } }
}
mod m4 {
    #[derive(Debug)] struct P { n: i32, s: String }
    pub fn run() { let v = vec![P { n: 1, s: "a".into() }, P { n: 5, s: "b".into() }]; let w: Vec<&P> = v.iter().collect(); let mut big: Vec<&&P> = Vec::new(); for p in &w { if p.n > 0 { big.push(p); } println!("{} {}", p.s, p.n + 1); } big.sort_by(|a, b| b.n.cmp(&a.n)); for p in big.iter() { println!("{} {:?}", p.s, p); } let names = ["x", "yy"]; let mut long: Vec<&&str> = Vec::new(); for n in names.iter() { if n.len() > 1 { long.push(n); } } println!("{:?} {}", long, long[0].len()); let mut last: Option<&&str> = None; for n in &names { last = Some(n); } println!("{:?}", last); }
}
fn main() {
    m0::run();
    m1::run();
    m2::run();
    m3::run();
    m4::run();
}
