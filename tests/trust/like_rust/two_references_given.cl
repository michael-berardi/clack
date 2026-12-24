// `f(&n)` of an `n` that is a reference already, where a function takes a `&&T`.
struct P { n: i64, s: String }
impl P { fn plus(&self, x: &&i64) -> i64 { self.n + **x } }
fn f(x: &&i64) -> i64 { **x + 1 }
fn g(x: &&String) -> usize { x.len() }
fn inner<'a>(x: &&'a P) -> &'a str { &x.s }
fn show<T: std::fmt::Display>(x: &&T) -> String { format!("<{}>", x) }
fn main() {
    let v = vec![1i64, 2]; let p = P { n: 5, s: "p".to_string() };
    for n in &v { println!("{} {}", f(&n), p.plus(&n)); } for n in v.iter() { println!("{} {}", f(&n), show(&n)); }
    let t = vec!["ab".to_string(), "c".to_string()]; for s in t.iter() { println!("{} {}", g(&s), show(&s)); }
    match &t[0] { m => println!("{}", g(&m)) } let q = vec![P { n: 1, s: "one".to_string() }]; let mut last = ""; for x in &q { last = inner(&x); } println!("{}", last);
}
