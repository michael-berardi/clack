// `unzip` and `partition` into any two collections, `Sum` and `Product` of a type of the program, `cycle`, `drain` of a text.
mod unzip1 {
use std::collections::{HashMap, HashSet, BTreeMap};
pub fn main() { let (a, b): (Vec<_>, Vec<_>) = vec![(1, "a"), (2, "b")].into_iter().unzip(); println!("{:?} {:?}", a, b); let (c, d): (HashSet<_>, Vec<String>) = ["x", "y"].iter().map(|s| (s.len(), s.to_string())).unzip(); println!("{:?} {:?}", c, d); let m: BTreeMap<_, _> = d.iter().cloned().zip(1..).collect(); println!("{:?}", m); let h: HashMap<&str, i32> = HashMap::from([("k", 1)]); let (k, v): (Vec<&str>, Vec<i32>) = h.iter().map(|(a, b)| (*a, *b)).unzip(); println!("{:?}{:?}", k, v); let r: Result<Vec<_>, std::num::ParseIntError> = "1 2 3".split(' ').map(|s| s.parse::<i32>()).collect(); println!("{:?}", r); let o: Option<Vec<_>> = vec![Some(1), None].into_iter().collect(); println!("{:?}", o); }
}
mod r_hs1 {
use std::collections::HashSet; pub fn main() { let v = vec![(1, 2)]; let (c, d): (HashSet<_>, HashSet<_>) = v.into_iter().unzip(); println!("{:?} {:?}", c, d); }
}
mod r_hs2 {
use std::collections::BTreeSet; pub fn main() { let v = vec![(1, 2)]; let (c, d): (BTreeSet<_>, Vec<_>) = v.into_iter().unzip(); let n: i32 = c.iter().sum(); println!("{:?} {:?} {}", c, d, n); }
}
mod r_sum {
#[derive(Debug, Clone, Copy, Default)] struct M(i32); impl std::iter::Sum for M { fn sum<I: Iterator<Item = M>>(it: I) -> M { let mut t = 0; for x in it { t += x.0; } M(t) } } impl<'a> std::iter::Sum<&'a M> for M { fn sum<I: Iterator<Item = &'a M>>(it: I) -> M { it.fold(M(0), |a, b| M(a.0 + b.0)) } } impl std::iter::Product for M { fn product<I: Iterator<Item = M>>(it: I) -> M { it.fold(M(1), |a, b| M(a.0 * b.0)) } } pub fn main() { let v = vec![M(2), M(3)]; println!("{:?} {:?} {:?}", v.iter().sum::<M>(), v.iter().copied().sum::<M>(), v.into_iter().product::<M>()); let t: M = std::iter::empty::<M>().sum::<M>(); println!("{:?}", t); }
}
mod r_ne {
struct T(String); impl T { fn s(&self) -> &str { &self.0 } } pub fn main() { let v = vec![T("1".into()), T("2".into())]; let k: Vec<&str> = v.iter().map(|t| t.s()).filter(|s| *s != "2").collect(); println!("{:?}", k); }
}
mod d1 {
pub fn main() { let mut s = "héllo wörld".to_string(); for c in s.drain(..3) { print!("{}|", c); } println!("{}", s); let t: String = s.drain(1..4).collect(); println!("{} {}", t, s); let n = s.drain(..).filter(|c| *c == 'r').count(); println!("{} {:?}", n, s); let mut u = "abc".to_string(); u.drain(..1); let w = u.drain(..).rev().collect::<String>(); println!("{:?} {:?}", u, w); }
}
mod e2 {
pub fn main() { for (i, x) in ["r", "g"].iter().cycle().enumerate().take(3) { print!("{}{} ", i, x); } println!(); let v = vec!["a".to_string(), "b".to_string()]; let w: Vec<String> = v.iter().cloned().cycle().take(5).collect(); println!("{:?}", w); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { unzip1::main(); r_hs1::main(); r_hs2::main(); r_sum::main(); r_ne::main(); d1::main(); e2::main(); }
