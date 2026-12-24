// CL4005
fn make(n: i64) -> impl Fn(i64) -> i64 { |x| x + n }
fn main() { println!("{}", make(1)(2)); }
