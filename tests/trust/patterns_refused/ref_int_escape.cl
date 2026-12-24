// CL4005
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() -> &i64 { let o = Some(1); match &o { Some(n) => n, None => panic!() } }
fn main() {}
