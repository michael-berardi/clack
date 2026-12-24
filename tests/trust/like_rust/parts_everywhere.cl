use std::collections::{BTreeMap, HashMap, HashSet};
fn largest<T: PartialOrd>(v: &[T]) -> &T { let mut m = &v[0]; for x in v { if x > m { m = x; } } m }
fn longest<'a, T>(v: &[&'a [T]]) -> &'a [T] { let mut m: &'a [T] = &[]; for x in v { if x.len() > m.len() { m = x; } } m }
fn same<T>(x: T) -> T { x }
trait Source { fn bytes(&self) -> &[u8]; fn head(&self, n: usize) -> &[u8] { &self.bytes()[..n] } }
struct A(Vec<u8>); struct B { s: String }
impl Source for A { fn bytes(&self) -> &[u8] { &self.0 } }
impl Source for B { fn bytes(&self) -> &[u8] { self.s.as_bytes() } fn head(&self, n: usize) -> &[u8] { &self.bytes()[1..n + 1] } }
fn total(v: &[Box<dyn Source>]) -> usize { v.iter().map(|s| s.head(1).len() + s.bytes().len()).sum() }
struct Holder<'a> { part: Option<&'a [i32]>, all: &'a [i32] }
impl<'a> Holder<'a> { fn set(&mut self, n: usize) { self.part = self.all.get(n..); } fn first(&self) -> Option<&'a i32> { self.part.and_then(|p| p.first()) } }
fn main() {
    let v = vec![3, 9, 4]; println!("{} {:?}", largest(&v), same(&v[1..]));
    let a = [1u8, 2, 3]; let b = [7u8, 8, 9, 10]; let l = longest(&[&a[..], &b[1..], &b]); println!("{:?}", l);
    let s: Vec<Box<dyn Source>> = vec![Box::new(A(vec![1, 2])), Box::new(B { s: "xyz".to_string() })]; println!("{} {:?} {:?}", total(&s), s[0].head(1), s[1].head(2));
    let mut h = Holder { part: None, all: &v }; h.set(1); println!("{:?} {:?}", h.part, h.first()); h.set(9); println!("{:?} {:?}", h.part, h.first());
    let mut m: HashMap<u8, &[u8]> = HashMap::new(); for c in b.chunks(3) { m.insert(c[0], c); } println!("{:?} {:?}", m.get(&7), m.get(&10).map(|c| c.len()));
    let set: HashSet<&[u8]> = [&a[..2], &b[..2], &[1, 2]].into_iter().collect(); println!("{} {}", set.len(), set.contains(&a[..2]));
    let mut t: BTreeMap<&[u8], i32> = BTreeMap::new(); t.insert(&b[1..], 1); t.insert(&a, 2); println!("{:?}", t);
    let cut = |n: usize| &v[n..]; println!("{:?} {:?}", cut(1), cut(3)); let f: Box<dyn Fn(usize) -> usize> = Box::new(|n| v[n..].len()); println!("{}", f(2));
    let mut parts: Vec<&[u8]> = b.windows(2).collect(); parts.sort_by(|x, y| y.cmp(x)); println!("{:?}", parts); parts.retain(|p| p[0] != 8); println!("{:?} {:?}", parts, parts.iter().map(|p| p.len()).sum::<usize>());
    let nested: &[&[i32]] = &[&[1, 2], &[], &v[1..]]; for (i, n) in nested.iter().enumerate() { print!("{} {:?} ", i, n); } println!("{}", nested.concat().len());
    let o: Option<&[i32]> = v.get(0..2); if let Some([x, y]) = o { println!("{} {}", x, y); } match o { Some(p) if p.len() == 3 => println!("three"), Some(p) => println!("{}", p.len()), None => {} }
    let w = v[1..].to_vec(); let z = v[..2].iter().rev().map(|x| x * 2).collect::<Vec<_>>(); println!("{:?} {:?} {}", w, z, v[1..] == w[..]);
}
