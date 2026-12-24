// CL4005
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() -> &String { let o = Some(String::from("a")); match &o { Some(s) => s, None => panic!() } }
fn main() {}
