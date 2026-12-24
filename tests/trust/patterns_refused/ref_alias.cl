// CL4004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f() { let mut o = Some(1); match o { Some(ref mut a) => { o = None; *a += 1; } None => {} } }
fn main() {}
