// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(p: P) -> i64 { match p { P { a: 0, .. } => 1 } }
fn main() {}
