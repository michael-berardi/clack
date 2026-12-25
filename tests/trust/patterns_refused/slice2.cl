// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(v: &Vec<i64>) -> i64 { match v.as_slice() { [] => 0, [0, ..] => 2, [.., 1] => 3 } }
fn main() {}
