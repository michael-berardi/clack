// CL3003
fn again(n: i64, f: &dyn Fn(i64) -> i64) -> i64 { if n == 0 { 0 } else { again(n - 1, f) + f(n) } }
fn main() { println!("{}", again(3, &|x| x)); }
