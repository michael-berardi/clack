// CL4005
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() -> &String { let e = E::A(Some(String::from("a"))); match &e { E::A(Some(s)) => s, _ => panic!() } }
fn main() {}
