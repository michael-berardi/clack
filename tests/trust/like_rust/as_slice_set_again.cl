struct B { d: Vec<u8> } impl B { fn all(&self) -> &[u8] { &self.d } fn v(&self) -> &Vec<u8> { &self.d } }
fn main() { let v = vec![1, 2, 3]; let mut c = v.as_slice(); c = &c[1..]; println!("{:?}", c); let b = B { d: vec![1, 2, 3] }; let mut p = b.all(); while p.len() > 1 { p = &p[1..]; } println!("{:?}", p); let mut q: &[u8] = b.v(); q = &q[2..]; println!("{:?}", q);
 let mut s = "a b".as_bytes(); s = &s[1..]; println!("{:?}", s); let mut k = b.d.as_ref() as &[u8]; k = &k[1..]; println!("{:?}", k); let mut z = b.v(); let e = vec![9u8]; if z.len() > 1 { z = &e; } println!("{:?}", z); }
