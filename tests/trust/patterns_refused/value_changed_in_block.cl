// CL4004
struct P { a: i64, s: String }
fn f() { let mut o = Some(String::new()); let z = String::new(); let r = match &o { None => &z, Some(s) => { s } }; o = None; println!("{}", r); }
fn main() {}
