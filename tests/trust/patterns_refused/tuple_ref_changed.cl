// CL4004
struct P { a: i64, s: String }
fn f() { let mut a = Some(String::new()); let b = Some(1); match (&a, &b) { (Some(x), Some(y)) => { a = None; println!("{}", x); } _ => {} } }
fn main() {}
