// A `&` that a pattern gives stays one: in pairs, options and lists, through closures and loops.
mod r_mp1 {
fn show<K: std::fmt::Debug, V: std::fmt::Debug, I: IntoIterator<Item = (K, V)>>(all: I) { for (k, v) in all { println!("{:?} {:?}", k, v); } } pub fn main() { let m = vec![("a".to_string(), 1)]; show(m.iter().map(|(k, v)| (k, v))); }
}
mod r_mp2 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let r: Vec<(&String, &i32)> = m.iter().map(|(k, v)| (k, v)).collect(); println!("{:?}", r); for (k, v) in m.iter().map(|(k, v)| (k, v)) { println!("{} {}", k, *v + 1); } }
}
mod v1 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let r: Vec<&i32> = m.iter().map(|(_, v)| v).collect(); println!("{:?}", r); }
}
mod v2 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let r: Vec<(&i32, i32)> = m.iter().map(|(_, v)| (v, 2)).collect(); println!("{:?}", r); }
}
mod v4 {
fn f(m: &Vec<(String, i32)>) -> Vec<(&String, &i32)> { let mut out = vec![]; for (k, v) in m { out.push((k, v)); } out } pub fn main() { let m = vec![("a".to_string(), 1)]; println!("{:?}", f(&m)); }
}
mod v5 {
fn f(m: &Vec<(String, i32)>) -> Option<(&String, &i32)> { for (k, v) in m.iter() { if *v > 0 { return Some((k, v)); } } None } pub fn main() { let m = vec![("a".to_string(), 1)]; println!("{:?}", f(&m)); }
}
mod v6 {
use std::collections::HashMap; pub fn main() { let m = HashMap::from([("a", 1)]); let mut r: Vec<(&&str, &i32)> = m.iter().collect(); r.sort_by(|a, b| b.1.cmp(a.1)); println!("{:?}", r); let mut q: Vec<_> = m.iter().map(|(k, v)| (v, k)).collect(); q.sort(); println!("{:?}", q); let t: Vec<(String, i32)> = m.iter().map(|(k, v)| (k.to_string(), *v)).collect(); println!("{:?}", t); }
}
mod v7 {
struct P { n: i32, s: String } pub fn main() { let v = vec![P { n: 1, s: "x".into() }]; let r: Vec<(&i32, &str)> = v.iter().map(|P { n, s }| (n, s.as_str())).collect(); println!("{:?}", r); let o = Some((1, 2)); let q: Option<(&i32, &i32)> = o.as_ref().map(|(a, b)| (b, a)); println!("{:?}", q); }
}
mod v8 {
struct P { n: i32, m: i32 } impl P { fn both(&self) -> (&i32, &i32) { let P { n, m } = self; (n, m) } fn one(&self) -> Option<&i32> { let P { n, .. } = self; Some(n) } fn big(&self) -> &i32 { match self { P { n, m } if n > m => n, P { m, .. } => m } } } pub fn main() { let p = P { n: 1, m: 2 }; println!("{:?} {:?} {}", p.both(), p.one(), p.big()); let r = &(1, "z"); let (a, b) = r; let t = (a, b); println!("{:?}", t); }
}
mod w1 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let mut r: Vec<&i32> = Vec::new(); for i in 0..m.len() { let it = &m[i]; let (_, v) = it; r.push(v); } println!("{:?}", r); }
}
mod w3 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let mut r: Vec<&i32> = Vec::new(); for i in 0..m.len() { let it = &m[i]; let x = { let (_, v) = it; v }; r.push(x); } println!("{:?}", r); }
}
mod w5 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let r: Vec<&i32> = m.iter().map(|x| { let (_, v) = x; v }).collect(); println!("{:?}", r); }
}
mod x3 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let r: Vec<&i32> = m.iter().map(|(_, v)| -> &i32 { v }).collect(); println!("{:?}", r); }
}
mod x5 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let mut r: Vec<(&i32, i32)> = Vec::new(); for i in 0..m.len() { let it = &m[i]; r.push({ let (_, v) = it; (v, 2) }); } println!("{:?}", r); }
}
mod y6 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let r = m.iter().map(|(_, v)| v).max(); println!("{:?}", r); }
}
mod z1 {
pub fn main() { let o = Some((1, 2)); let q: Option<(&i32, &i32)> = match &o { Some(v) => { let (a, b) = v; Some((b, a)) } None => None }; println!("{:?}", q); }
}
mod z3 {
pub fn main() { let o = Some((1, 2)); let q: Option<&i32> = o.as_ref().map(|(a, _)| a); println!("{:?}", q); let z = o.as_ref().map(|v| &v.1); println!("{:?}", z); }
}
mod z4 {
pub fn main() { let m = vec![("a".to_string(), 3), ("b".to_string(), 9), ("c".to_string(), 4)]; println!("{:?} {:?}", m.iter().map(|(_, v)| v).min(), m.iter().max_by_key(|(_, v)| *v)); println!("{:?}", m.iter().find(|(k, _)| k == "b").map(|(_, v)| v)); println!("{:?}", m.iter().filter_map(|(k, v)| if *v > 3 { Some((v, k)) } else { None }).collect::<Vec<_>>()); let l = m.iter().map(|(k, v)| (v, k)).last(); println!("{:?}", l); println!("{:?}", m.iter().map(|(_, v)| v).copied().sum::<i32>()); println!("{:?}", m.iter().map(|(k, v)| (v, k)).min_by(|a, b| a.0.cmp(b.0))); println!("{:?}", m.iter().map(|(k, v)| (v, k)).nth(1)); let best = m.iter().map(|(_, v)| v).reduce(|a, b| if a > b { a } else { b }); println!("{:?}", best); let (big, small): (Vec<&(String, i32)>, Vec<_>) = m.iter().partition(|(_, v)| *v > 3); println!("{:?} {:?}", big, small); }
}
mod z5 {
pub fn main() { let o = Some((1, 2)); let q: Option<&i32> = match &o { Some(v) => { let (a, _) = v; Some(a) } None => None }; println!("{:?}", q); }
}
mod z6 {
pub fn main() { let o = Some((1, 2)); let q: Option<&i32> = match &o { Some((a, _)) => Some(a), None => None }; println!("{:?}", q); let r = match &o { Some((_, b)) => Some(b), None => None }; println!("{:?}", r); }
}
mod z11 {
pub fn main() { let m = vec![("a".to_string(), 3), ("b".to_string(), 9)]; println!("{:?}", m.iter().map(|(k, v)| (v, k)).nth(1));  println!("{:?}", m.iter().filter_map(|(k, v)| if *v > 3 { Some((v, k)) } else { None }).collect::<Vec<_>>());}
}
mod q6 {
fn f(o: &Option<(i32, String)>) -> Option<&i32> { o.as_ref().map(|(a, _)| a) } fn g(o: &Option<(i32, String)>) -> Option<(&String, &i32)> { o.as_ref().map(|(a, b)| (b, a)) } pub fn main() { let o = Some((1, "x".to_string())); println!("{:?} {:?}", f(&o), g(&o)); }
}
mod s1 {
pub fn main() { let o = Some((1, 2)); let q = match o.as_ref() { Some(v) => { let (a, _) = v; Some(a) } None => None }; println!("{:?}", q); }
}
mod s6 {
pub fn main() { let v = vec![(1, 2)]; let q = v.first().map(|(a, _)| a); println!("{:?}", q); let q = v.iter().find(|p| p.0 > 0).map(|(a, _)| a); println!("{:?}", q); let q = v.get(0).map(|(a, b)| (b, a)); println!("{:?}", q);  if let Some((a, _)) = v.first() { let r: Option<&i32> = Some(a); println!("{:?}", r); } }
}
mod a1 {
pub fn main() { let v = vec![(1, 2)]; let q = match { let mut f: Option<&(i32, i32)> = None; for x in &v { f = Some(x); } f } { Some(w) => { let (a, _) = w; Some(a) } None => None }; println!("{:?}", q); }
}
mod a2 {
pub fn main() { let v = vec![(1, 2)]; let mut f: Option<&(i32, i32)> = None; for x in &v { f = Some(x); } let q = match f { Some(w) => { let (a, _) = w; Some(a) } None => None }; println!("{:?}", q); }
}
mod a3 {
pub fn main() { let v = vec![(1, 2)]; let f = v.iter().find(|p| p.0 > 0); let q = match f { Some(w) => { let (a, _) = w; Some(a) } None => None }; println!("{:?}", q); }
}
mod a4 {
pub fn main() { let v = vec![(1, 2)]; let q = match v.iter().find(|p| p.0 > 0) { Some(w) => { let (a, _) = w; Some(a) } None => None }; println!("{:?}", q); if let Some((a, b)) = v.iter().find(|p| p.0 > 0) { let r: Vec<&i32> = vec![a, b]; println!("{:?}", r); } }
}
mod a5 {
pub fn main() { let v = vec![(1, 2)]; let q = if let Some((a, _)) = v.first() { Some(a) } else { None }; println!("{:?}", q); let k = v.last().and_then(|(a, b)| if a > b { Some(a) } else { Some(b) }); println!("{:?}", k); let t = v.iter().rev().next().map(|(a, b)| (a, b)); println!("{:?}", t); let z = v.iter().max_by_key(|(a, _)| *a).map(|(_, b)| b).unwrap_or(&0); println!("{}", z); }
}
mod e6 {
fn big(v: &[i32]) -> Option<&i32> { let mut b = v.first()?; for x in v.iter() { if x > b { b = x; } } for x in v { if x > b { b = x; } } for x in v.iter().skip(1) { if *x > *b { b = x; } } Some(b) } pub fn main() { println!("{:?}", big(&[3, 9, 2])); }
}
mod e7 {
fn big<T: PartialOrd>(v: &[T]) -> Option<&T> { let mut b = v.first()?; for x in v { if x > b { b = x; } } Some(b) } pub fn main() { println!("{:?} {:?}", big(&[3, 9, 2]), big(&["a".to_string(), "b".to_string()])); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { r_mp1::main(); r_mp2::main(); v1::main(); v2::main(); v4::main(); v5::main(); v6::main(); v7::main(); v8::main(); w1::main(); w3::main(); w5::main(); x3::main(); x5::main(); y6::main(); z1::main(); z3::main(); z4::main(); z5::main(); z6::main(); z11::main(); q6::main(); s1::main(); s6::main(); a1::main(); a2::main(); a3::main(); a4::main(); a5::main(); e6::main(); e7::main(); }
