// CL4004
struct P { a: i64, s: String }
fn f() { let mut v = vec![P { a: 1, s: String::from("x") }]; let mut n = { let r = &v[0]; match r { k => k } }; let m = n; v.clear(); println!("{}", m.s); }
fn main() {}
