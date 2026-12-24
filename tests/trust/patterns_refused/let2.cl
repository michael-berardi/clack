// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(o: (Option<i64>, i64)) -> i64 { let (Some(x), y) = o; x + y }
fn main() {}
