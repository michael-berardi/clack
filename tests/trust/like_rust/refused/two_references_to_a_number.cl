// CL6001
fn main() { let n = 5; let r0 = &n; let mut a: &_; a = &r0; if true { a = &n; } println!("{}", **a); }
