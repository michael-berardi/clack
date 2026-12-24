// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(c: K) -> i64 { match c { K::R => 1, K::G => 2, K::B if 1 > 0 => 3 } }
fn main() {}
