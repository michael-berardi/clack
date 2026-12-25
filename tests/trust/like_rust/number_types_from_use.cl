// A number in a pair or an option gets its type from what it is used as.
mod n1 {
fn f(m: &Vec<(String, i32)>) -> usize { m.len() } pub fn main() { let m = vec![("a".to_string(), 1)]; println!("{:?}", f(&m)); }
}
mod n2 {
fn f(m: &[(&str, u8)]) -> usize { m.len() } pub fn main() { let m = vec![("a", 1)]; println!("{:?}", f(&m)); println!("{}", f(&[("b", 2), ("c", 3)])); }
}
mod n3 {
fn f(m: Option<&(i32, u8)>) -> usize { m.is_some() as usize } pub fn main() { let m = (1, 2); println!("{:?}", f(Some(&m))); let o = Some((3, 4)); println!("{}", f(o.as_ref())); }
}
mod n4 {
struct S { v: Vec<(String, u16)>, o: Option<(u8, f32)> } pub fn main() { let v = vec![("a".to_string(), 1)]; let o = Some((1, 2.5)); let s = S { v, o }; println!("{:?} {:?}", s.v, s.o); }
}
mod n5 {
fn f(m: &Vec<(String, i32)>) -> usize { m.len() } pub fn main() { let mut m = vec![]; m.push(("a".to_string(), 1)); m.extend([("b".to_string(), 2)]); println!("{:?}", f(&m)); let mut t = Vec::new(); for i in 0..3 { t.push((i.to_string(), i)); } println!("{}", f(&t)); }
}
mod n6 {
fn f(m: &[Vec<u32>]) -> u32 { m.iter().flatten().sum() } pub fn main() { let m = vec![vec![1, 2], vec![3]]; println!("{}", f(&m)); let g = [[1u8, 2], [3, 4]]; let k = vec![[0, 1]; 2]; let r: u32 = k.iter().map(|a| a[1]).sum(); println!("{} {}", g[1][0], r); }
}
mod n7 {
fn f(m: Option<u8>, r: Result<u16, String>) -> usize { m.unwrap() as usize + r.unwrap() as usize } fn g(t: &(u8, &str)) -> u8 { t.0 } pub fn main() { let o = Some(1); let r = Ok(2); println!("{}", f(o, r)); let t = (7, "x"); println!("{}", g(&t)); let mut acc = vec![(0, 0.0)]; acc[0].0 += 1u32; acc[0].1 += 1.5f32; println!("{:?}", acc); let mut best = None; for x in [3i32, 9, 4] { if best.map_or(true, |b| x > b) { best = Some(x); } } println!("{:?}", best); let (mut lo, mut hi) = (0, 0); for x in [1u8, 5] { lo += x; hi = hi.max(x); } println!("{} {}", lo, hi); }
}
mod n8x {
use std::collections::HashMap; struct C { hits: HashMap<String, (u32, f32)>, last: Option<(u8, u8)> } fn mk() -> C { let mut hits = HashMap::new(); hits.insert("a".to_string(), (1, 0.5)); let last = Some((255, 1)); C { hits, last } } pub fn main() { let mut c = mk(); let e = c.hits.entry("a".into()).or_insert((0, 0.0)); e.0 += 1; e.1 *= 2.0; println!("{:?} {:?} {}", c.hits, c.last, c.last.map(|(a, b)| a.wrapping_add(b)).unwrap()); let xs: Vec<(usize, char)> = "ab".chars().enumerate().collect(); let mut ys = xs.clone(); ys.push((9, 'z')); println!("{:?}", ys); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { n1::main(); n2::main(); n3::main(); n4::main(); n5::main(); n6::main(); n7::main(); n8x::main(); }
