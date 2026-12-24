fn half<'a>(v: &'a mut [i32]) -> &'a mut [i32] { let n = v.len() / 2; &mut v[..n] }
fn main() { let mut v = vec![1, 2, 3, 4]; { let h = half(&mut v); h[0] = 9; h[1] = 8; } println!("{:?}", v); half(&mut v)[1] = 5; println!("{:?}", v); }
