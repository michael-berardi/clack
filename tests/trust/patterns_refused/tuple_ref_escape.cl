// CL4005
struct P { a: i64, s: String }
fn f() -> &String { let a = Some(String::new()); let b = Some(1); match (&a, &b) { (Some(x), _) => x, _ => panic!() } }
fn main() {}
