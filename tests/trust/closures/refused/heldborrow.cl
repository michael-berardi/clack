// CL4004
fn main() { let mut n = 1; let f = |x: i64| x + n; n = 5; println!("{}", f(1)); }
