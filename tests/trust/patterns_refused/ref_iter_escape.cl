// CL4005
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() -> &String { let v = vec![String::from("a")]; for s in v.iter() { return s; } panic!() }
fn main() {}
