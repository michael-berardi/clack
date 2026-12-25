// CL3008
// rustc: error[E0596]
fn f(v: &Vec<i32>) { let s = &mut v[1..]; s[0] = 2; } fn main() { let v = vec![1, 2, 3]; f(&v); println!("{:?}", v); }
