// CL4004
// rustc: error[E0499]
fn main() { let mut v = vec![1, 2, 3, 4]; let (a, b) = v.split_at_mut(2); let c = &mut a[..]; std::mem::swap(&mut c[0], &mut a[1]); b[0] = 1; println!("{:?}", v); }
