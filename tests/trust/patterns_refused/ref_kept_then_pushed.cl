// CL4004
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() { let mut v = vec![String::from("a")]; let mut o = String::new(); let mut r = &o; for s in &v { r = s; } v.clear(); println!("{}", r); }
fn main() {}
