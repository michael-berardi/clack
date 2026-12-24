// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(n: (bool,bool)) -> i64 { match n { (true, _) => 1, (_, true) => 2 } }
fn main() {}
