// CL4004
fn main() { let mut a: &mut [i32] = &mut []; let mut v = vec![1, 2, 3]; { let (x, y) = v.split_at_mut(1); a = y; x[0] = 1; } drop(v); println!("{:?}", a); }
