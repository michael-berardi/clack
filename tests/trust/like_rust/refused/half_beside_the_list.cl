// CL4004
fn two(a: &mut [i32], b: &mut Vec<i32>) { b.push(3); a[0] += 1; } fn main() { let mut v = vec![0, 1, 2]; let (a, _b) = v.split_at_mut(1); two(a, &mut v); println!("{:?}", v); }
