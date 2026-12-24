// A struct with its path: made, taken apart in patterns, with type parameters and without, and two of one name.
use std::collections::BinaryHeap;
mod m { #[derive(Debug, Clone)] pub struct W(pub i64); #[derive(Debug, Clone)] pub struct G<T>(pub T); #[derive(Debug)] pub struct Q { pub n: i64 } pub mod k { #[derive(Debug)] pub struct P<A, B>(pub A, pub B); pub struct R<T> { pub n: T } } }
mod o { #[derive(Debug)] pub struct G<T>(pub T, pub T); }
fn main() {
    let a = m::W(3); let m::W(x) = a.clone(); let b = m::G(4); let m::G(y) = b.clone(); println!("{} {} {:?} {:?}", x, y, a, b);
    let p = m::k::P("a", 2.5); if let m::k::P(s, _) = &p { println!("{} {:?}", s, p); } let m::k::R { n } = m::k::R { n: 'c' }; println!("{}", n);
    let t = o::G(1u8, 2); println!("{:?} {}", t, match &t { o::G(1, z) => *z, o::G(_, _) => 0 });
    match Some(m::Q { n: 7 }) { Some(m::Q { n: 7 }) => println!("seven"), Some(m::Q { n }) => println!("{}", n), None => {} }
    let mut h = BinaryHeap::new(); for i in [2, 1, 3] { h.push(std::cmp::Reverse((i, "x"))); } while let Some(std::cmp::Reverse((i, _))) = h.pop() { print!("{} ", i); } println!();
    let all: Vec<m::W> = vec![1, 2].into_iter().map(m::W).collect(); println!("{:?}", all);
}
