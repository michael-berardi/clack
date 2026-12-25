// CL4003
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(o: Option<String>) { match o { Some(s) if s.len() > 0 => {} _ => {} } let t = o; }
fn main() {}
