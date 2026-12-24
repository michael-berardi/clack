// CL4005
fn main() { let v = vec![1i64, 2]; let z = 9i64; let y = &z; let mut r: &&i64 = &y; for n in v.iter() { if *n == 1 { r = &n; } } println!("{}", r); }
