// CL4004
struct P { a: i64, s: String }
fn f() { let mut v = vec![P { a: 1, s: String::from("x") }]; let n = match &v[0] { k => k }; v.pop(); println!("{}", n.s); }
fn main() {}
