// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(e: E) -> i64 { match e { E::A(Some(true)) => 1, E::A(None) => 2, E::B(..) => 3, E::C => 4 } }
fn main() {}
