use std::collections::HashMap; use std::hash::{Hash, Hasher};
struct Name(String);
impl PartialEq for Name { fn eq(&self, o: &Name) -> bool { self.0.eq_ignore_ascii_case(&o.0) } } impl Eq for Name {}
impl Hash for Name { fn hash<H: Hasher>(&self, state: &mut H) { self.0.to_ascii_lowercase().hash(state); } }
fn main() { others(); let mut m = HashMap::new(); m.insert(Name("Ab".to_string()), 1); println!("{:?}", m.get(&Name("aB".to_string()))); }
struct Fnv(u64);
impl Hasher for Fnv { fn finish(&self) -> u64 { self.0 } fn write(&mut self, b: &[u8]) { for x in b { self.0 ^= *x as u64; self.0 = self.0.wrapping_mul(0x100000001b3); } } }
fn of<T: Hash>(t: &T) -> u64 { let mut h = Fnv(0xcbf29ce484222325); t.hash(&mut h); h.finish() }
#[derive(Hash, PartialEq, Eq, Clone)] enum E { A, B(u8), C { x: i64 } }
fn others() { println!("{:x} {:x} {:x} {:x} {:x}", of(&"abc"), of(&5u32), of(&E::A), of(&E::B(2)), of(&vec![E::C { x: 1 }])); let mut s = std::collections::HashSet::new(); s.insert(E::B(1)); println!("{} {}", s.contains(&E::B(1)), s.contains(&E::A)); }
