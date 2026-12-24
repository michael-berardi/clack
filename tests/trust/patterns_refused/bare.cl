// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
use K::*; fn f(o: Option<K>) -> i64 { match o { Some(R) => 1, None => 2 } }
fn main() {}
