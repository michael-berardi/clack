// CL4005
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() -> &String { let p = P { name: String::from("a"), n: 1 }; match &p { P { name, .. } => name } }
fn main() {}
