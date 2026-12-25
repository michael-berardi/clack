fn next<'a>(v: &mut &'a mut [u8], n: usize) -> &'a mut [u8] { let all = std::mem::take(v); let (a, b) = all.split_at_mut(n); *v = b; a }
fn main() { let mut b = vec![0u8; 5]; { let mut r: &mut [u8] = &mut b; let x = next(&mut r, 2); let y = next(&mut r, 1); x[0] = 1; y[0] = 2; r[1] = 3; } println!("{:?}", b); }
