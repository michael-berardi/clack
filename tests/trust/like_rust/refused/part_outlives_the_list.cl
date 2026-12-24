// CL4005
fn pick<'a>(a: &'a mut [i32], n: usize) -> &'a mut [i32] { &mut a[n..] } fn main() { let w: &mut [i32]; { let mut v = vec![0, 1, 2, 3]; w = pick(&mut v, 1); } w[0] = 1; }
