fn fixed<const N: usize>(v: &[u8]) -> Result<[u8; N], String> { if v.len() != N { return Err(format!("want {} have {}", N, v.len())); } let mut o = [0u8; N]; for i in 0..N { o[i] = v[i]; } Ok(o) }
fn count<const N: usize>(a: [i64; N]) -> usize { let mut s = 0; for x in a { s += x; } N + s as usize }
struct Ring<T, const N: usize> { d: [T; N], at: usize }
impl<T: Copy + Default, const N: usize> Ring<T, N> { fn new() -> Self { Ring { d: [T::default(); N], at: 0 } } fn put(&mut self, t: T) { self.d[self.at % N] = t; self.at += 1; } }
fn main() { let r: Result<[u8; 3], String> = fixed(&[1, 2, 3]); println!("{:?}", r); println!("{:?}", fixed::<2>(&[1])); println!("{}", count([1, 2, 3])); let mut r: Ring<i64, 2> = Ring::new(); r.put(1); r.put(2); r.put(3); println!("{:?}", r.d); }
