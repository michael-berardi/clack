fn parts(v: &mut [i32], n: usize) -> (&mut [i32], &mut [i32]) { v.split_at_mut(n) }
fn main() { let mut v = vec![1, 2, 3, 4, 5, 6]; let (a, b) = parts(&mut v, 2); a[0] = b[0]; b[1] = 9; println!("{:?}", v);
 let mut all: Vec<&mut [i32]> = Vec::new(); for c in v.chunks_mut(4) { all.push(c); } all[1][0] = 7; all[0][3] = 8; println!("{:?}", v);
 for x in v[2..].iter_mut().rev().take(2) { *x = 0; } println!("{:?}", v); for x in parts(&mut v, 3).0 { *x = 1; } println!("{:?}", v);
 for c in v.chunks_exact_mut(4) { c.reverse(); } for c in v.rchunks_mut(4) { c[0] = 5; } println!("{:?}", v); for p in v.split_mut(|x| *x == 5) { if !p.is_empty() { p[0] = 3; } } println!("{:?}", v); }
