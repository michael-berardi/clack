// CL4004
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() { let mut v = vec![String::from("a")]; for s in &v { v.push(String::from("b")); println!("{}", s); } }
fn main() {}
