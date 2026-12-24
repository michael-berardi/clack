// CL4004
// rustc: error[E0499]
fn main() { let mut v = vec![1, 2, 3]; let c: Vec<&mut [i32]> = v.chunks_mut(2).collect(); v[0] = 5; println!("{:?}", c); }
