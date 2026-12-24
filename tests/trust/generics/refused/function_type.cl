// CL3003
fn f(x: impl Fn(i64) -> i64) -> i64 { x(1) } fn g(a: String) -> i64 { 1 } fn main() { println!("{}", f(g)); }
