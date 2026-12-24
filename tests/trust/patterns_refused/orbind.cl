// CL2001
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(e: E) { match e { E::B(a, _) | E::B(_, b) => {} _ => {} } }
fn main() {}
