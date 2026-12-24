fn inc(v: &mut [i32]) { for x in v.iter_mut() { *x += 1; } }
fn main() { let mut v = vec![1, 2, 3, 4]; inc(&mut v[1..3]); println!("{:?}", v); let mut a = [1, 2, 3]; inc(&mut a[1..]); println!("{:?}", a); }
