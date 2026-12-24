// CL3008
// rustc: error[E0596]
fn main() { let v = vec![1, 2, 3]; let s = &mut v[1..]; s[0] = 5; println!("{:?}", v); }
