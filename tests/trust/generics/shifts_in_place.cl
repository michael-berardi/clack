struct S { v: Vec<u8>, n: u32 }
fn at() -> usize { print!("once "); 1 }
fn main() { let mut s = S { v: vec![1, 200], n: 1 }; let k: u32 = 3; s.v[at()] <<= 1; s.n <<= k; s.n |= 1; s.n >>= 1; let y: Vec<Vec<i64>>= vec![vec![1]]; println!("{:?} {} {:?}", s.v, s.n, y); let mut a = [1i64, -16]; a[1] >>= 2; let mut u: u64 = 1; u <<= 40; println!("{:?} {}", a, u); }
