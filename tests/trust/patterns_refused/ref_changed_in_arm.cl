// CL4004
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() { let mut o = Some(String::from("a")); match &o { Some(s) => { o = None; println!("{}", s); } None => {} } }
fn main() {}
