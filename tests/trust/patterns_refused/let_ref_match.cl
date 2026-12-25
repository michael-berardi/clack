// CL4004
struct P { a: i64, s: String }
fn f() { let mut p = P { a: 1, s: String::from("x") }; let r = &p; match r { P { s, .. } => { p.s = String::from("y"); println!("{}", s); } } }
fn main() {}
