// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(v: &[bool]) -> i64 { match v { [] => 0, [true, ..] => 2, [.., false] => 3 } }
fn main() {}
