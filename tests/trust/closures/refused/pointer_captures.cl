// CL3003
fn main() { let k = 2; let f: fn(i64) -> i64 = |x| x + k; println!("{}", f(1)); }
