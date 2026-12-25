fn eat(mut v: &mut [u8], n: usize) -> usize { let mut k = 0; while !v.is_empty() { let (a, b) = v.split_at_mut(n.min(v.len())); a[0] = 9; v = b; k += 1; } k }
fn eat2(mut v: &mut [u8]) -> usize { let mut k = 0; while let Some((a, b)) = v.split_first_mut() { *a += 1; v = b; k += 1; } k }
struct Out<'a> { left: &'a mut [u8] } impl<'a> Out<'a> { fn put(&mut self, d: &[u8]) { let (a, b) = std::mem::take(&mut self.left).split_at_mut(d.len()); a.copy_from_slice(d); self.left = b; } }
fn main() { let mut v = vec![0u8; 7]; println!("{} {:?}", eat(&mut v, 3), v); println!("{}", eat2(&mut v[2..])); println!("{:?}", v); { let mut o = Out { left: &mut v }; o.put(&[1, 2]); o.put(&[3]); println!("{}", o.left.len()); } println!("{:?}", v); }
