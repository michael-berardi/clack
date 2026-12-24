// What is taken from a queue of references does not lend the queue; a list of references grows by where things are.
mod y21 {
use std::collections::VecDeque; struct T { v: i32, k: Vec<T> } pub fn main() { let t = T { v: 1, k: vec![T { v: 2, k: vec![] }] }; let mut q = VecDeque::new(); q.push_back(&t); let mut s = 0; while let Some(x) = q.pop_front() { s += x.v; for k in &x.k { q.push_back(k); } } println!("{}", s); }
}
mod y22 {
use std::collections::VecDeque; struct T { v: i32, k: Vec<T> } pub fn main() { let t = T { v: 1, k: vec![T { v: 2, k: vec![] }] }; let mut q = VecDeque::new(); q.push_back(&t); let mut s = 0; while let Some(x) = q.pop_front() { s += x.v; q.extend(x.k.iter()); } println!("{}", s); }
}
mod y23 {
use std::collections::{HashSet, VecDeque, HashMap}; pub fn main() { let g: HashMap<&str, Vec<&str>> = HashMap::from([("a", vec!["b", "c"]), ("b", vec!["c"]), ("c", vec![])]); let mut seen = HashSet::new(); let mut q = VecDeque::from(["a"]); let mut o = vec![]; while let Some(n) = q.pop_front() { if !seen.insert(n) { continue; } o.push(n); if let Some(v) = g.get(n) { q.extend(v.iter().copied()); for x in v { if !seen.contains(x) { q.push_back(x); } } } } println!("{:?}", o); }
}
mod y24 {
use std::collections::VecDeque; pub fn main() { let v = vec!["ab".to_string(), "c".to_string()]; let mut q: VecDeque<&String> = v.iter().collect(); let f = q.pop_front().unwrap(); q.push_back(f); q.push_back(&v[1]); let b = q.back().copied(); q.clear(); println!("{} {:?} {}", f, b, q.len()); }
}
mod x1 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let mut r: Vec<&i32> = Vec::new(); for i in 0..m.len() { let it = &m[i]; let x: &i32 = { let (_, v) = it; v }; r.push(x); } println!("{:?}", r); }
}
mod x3 {
pub fn main() { let m = vec![("a".to_string(), 1)]; let r: Vec<&i32> = m.iter().map(|(_, v)| -> &i32 { v }).collect(); println!("{:?}", r); }
}
mod o9 {
struct N { v: i32, kids: Vec<N> } impl N { fn deepest(&self) -> &N { let mut at = self; while let Some(k) = at.kids.iter().max_by_key(|k| k.v) { at = k; } at } fn find(&self, v: i32) -> Option<&N> { if self.v == v { return Some(self); } for k in &self.kids { if let Some(n) = k.find(v) { return Some(n); } } None } fn walk<'a>(&'a self, out: &mut Vec<&'a N>) { out.push(self); for k in &self.kids { k.walk(out); } } } pub fn main() { let n = N { v: 1, kids: vec![N { v: 2, kids: vec![] }, N { v: 3, kids: vec![N { v: 4, kids: vec![] }] }] }; let mut o = vec![]; n.walk(&mut o); println!("{} {:?} {:?}", n.deepest().v, n.find(3).map(|n| n.kids.len()), o.iter().map(|n| n.v).collect::<Vec<_>>()); let mut st = vec![&n]; let mut s = 0; while let Some(x) = st.pop() { s += x.v; st.extend(x.kids.iter()); } println!("{}", s); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { y21::main(); y22::main(); y23::main(); y24::main(); x1::main(); x3::main(); o9::main(); }
