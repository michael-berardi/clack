// CL6001
fn main() { let v: Vec<u8> = vec![1, 2, 3, 4]; let r0 = &v; let mut a: &_; a = &r0; if true { a = &v; } println!("{}", (*a)[3]); }
