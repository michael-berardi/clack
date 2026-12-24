// CL4005
// rustc: error[E0597]
fn main() { let s: &mut [i32]; { let mut v = vec![1, 2, 3]; s = &mut v[1..]; } s[0] = 2; println!("{:?}", s); }
