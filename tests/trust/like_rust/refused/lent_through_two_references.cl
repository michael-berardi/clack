// CL4004
struct P { s: String }
fn a<'a>(x: &&'a P) -> &'a String { &x.s }
fn main() { let mut p = P { s: "one".to_string() }; let r = { let x = &p; a(&x) }; p.s = String::from("t"); println!("{}", r); }
