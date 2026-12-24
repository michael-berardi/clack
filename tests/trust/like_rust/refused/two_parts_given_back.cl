// CL4004
fn pick<'a>(a: &'a mut [i32], n: usize) -> &'a mut [i32] { &mut a[n..] } fn main() { let mut v = vec![0, 1, 2, 3]; let a = pick(&mut v, 1); let b = pick(&mut v, 2); a[0] = 1; b[0] = 2; }
