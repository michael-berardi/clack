// CL4004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f() { let mut v = vec![String::new()]; match v.as_mut_slice() { [a, ..] => { v.clear(); a.push_str("x"); } [] => {} } }
fn main() {}
