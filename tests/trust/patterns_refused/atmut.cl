// CL4004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(e: &mut Option<i64>) { match e { x @ Some(y) => {} _ => {} } }
fn main() {}
