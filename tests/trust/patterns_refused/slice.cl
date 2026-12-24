// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(v: &[i64]) -> i64 { match v { [] => 0, [_, .., _] => 2 } }
fn main() {}
