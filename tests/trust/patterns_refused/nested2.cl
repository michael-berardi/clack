// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(e: E) -> i64 { match e { E::A(_) => 1, E::B(0, _) => 3, E::C => 4 } }
fn main() {}
