// CL3004
struct P { a: i64, s: String }
enum E { A(Option<bool>), B(i64, i64), C }
enum K { R, G, B }
fn f(v: &Vec<Option<i64>>) { for Some(x) in v { } }
fn main() {}
