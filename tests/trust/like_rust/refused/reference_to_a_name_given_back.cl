// CL4005
struct P { s: String }
fn a<'a>(x: &'a &P) -> &'a &'a P { x }
fn main() { let p = P { s: "one".to_string() }; let r; { let x = &p; let y = a(&x); r = &y.s; } println!("{}", r); let q; { let x = &p; q = &*a(&x); } println!("{}", q.s); }
