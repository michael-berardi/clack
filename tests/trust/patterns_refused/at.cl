// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(n: i64) -> i64 { match n { x @ 1..=5 => x } }
fn main() {}
