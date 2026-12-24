struct P { s: String, q: Q }
struct Q { v: Vec<String> }
fn a<'a>(x: &&'a P) -> &'a String { &x.q.v[0] }
fn b<'a>(x: &&&'a P) -> &'a str { x.s.as_str() }
fn c<'a>(x: &&'a P) -> &'a [String] { &x.q.v }
fn d<'a>(x: &&'a P) -> &'a Q { &(*x).q }
fn main() { let q = vec![P { s: "one".to_string(), q: Q { v: vec!["two".to_string()] } }]; let mut last = vec![]; let r; let s; { let x = &q[0]; last.push(a(&x).as_str()); last.push(b(&&x)); r = c(&x); s = d(&x); } println!("{:?} {:?} {}", last, r, s.v[0]); }
