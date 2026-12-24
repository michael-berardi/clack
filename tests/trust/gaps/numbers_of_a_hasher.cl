// What `DefaultHasher` gives is what it gives in Rust, for the types of the language, those of the library and those of a program; `impl Hash` and `impl Hasher` by hand
use std::collections::hash_map::DefaultHasher; use std::hash::{Hash, Hasher}; use std::path::{Path, PathBuf}; #[derive(Hash, Clone, PartialEq, Eq)] struct P { n: i32, s: String, o: Option<u8>, l: Vec<u16> } #[derive(Hash)] enum E { A, B(i64), C { x: char, y: bool } } #[derive(Hash)] enum One { It(u8) } #[derive(Hash, Clone, Copy)] enum K { X = 5, Y = 9 } #[derive(Hash)] struct U; #[derive(Hash)] struct W<T>(T, u32); fn h<T: Hash>(x: T) -> u64 { let mut h = DefaultHasher::new(); x.hash(&mut h); h.finish() } fn p() -> P { P { n: -3, s: "abc".into(), o: Some(7), l: vec![1, 2, 3] } }
fn p0() { println!("{:x} {:x} {:x} {:x}", h(1u8), h(1u16), h(-1i32), h(1u64)); }
fn p1() { println!("{:x} {:x} {:x} {:x}", h('ä'), h(true), h(5usize), h(-5isize)); }
fn p2() { println!("{:x} {:x} {:x}", h(1u128 << 70), h(-1i128), h(7i128)); }
fn p3() { println!("{:x} {:x} {:x}", h(""), h("abcdefgh"), h("abcdefghi".to_string())); }
fn p4() { println!("{:x} {:x} {:x}", h(vec![1i32, 2, 3]), h(vec!["a", "b"]), h(&[1u8, 2][..])); }
fn p5() { println!("{:x} {:x}", h(Some(1i32)), h(None::<i32>)); }
fn p6() { println!("{:x} {:x}", h((1i32, 2i32)), h((1u8, "x", 'c', false))); }
fn p7() { println!("{:x} {:x}", h(p()), h(&p())); }
fn p8() { println!("{:x} {:x} {:x}", h(E::A), h(E::B(4)), h(E::C { x: 'q', y: true })); }
fn p9() { println!("{:x} {:x} {:x} {:x}", h(One::It(3)), h(K::X), h(K::Y), h(U)); }
fn p10() { println!("{:x} {:x}", h(W("a", 1)), h(W(p(), 2))); }
fn p11() { println!("{:x} {:x}", h(Box::new(4i32)), h(std::sync::Arc::new("a".to_string()))); }
fn p12() { println!("{:x} {:x} {:x} {:x} {:x}", h(Path::new("/a/b")), h(Path::new("a//b/./c/")), h(PathBuf::from("/")), h(Path::new("")), h(Path::new("/x/longer-name/file.txt"))); }
fn p13() { println!("{:x}", h(std::ffi::OsString::from("abc"))); }
fn p14() { let mut a = DefaultHasher::new(); a.write(b"hello"); a.write_u8(1); a.write_u16(2); a.write_u32(3); a.write_u64(4); a.write_i32(-1); a.write_usize(6); println!("{:x}", a.finish()); a.write(&[1, 2, 3, 4, 5, 6, 7, 8, 9]); println!("{:x}", a.finish()); }
fn p15() { let a = DefaultHasher::new(); println!("{:x}", a.finish()); let mut b = a.clone(); "x".hash(&mut b); println!("{:x} {:x}", a.finish(), b.finish()); println!("{:x}", DefaultHasher::default().finish()); }
fn p16() { println!("{:x}", h([1i32, 2, 3])); println!("{:x}", h(std::time::Duration::from_millis(1500))); }
fn p17() { println!("{:x} {:x}", h("x".repeat(300)), h("é日本語".to_string())); }
fn p18() { let mut m = std::collections::HashMap::new(); m.insert(p(), 1); println!("{:?}", m.get(&p())); let mut s = std::collections::HashSet::new(); s.insert((1, 'a')); println!("{}", s.contains(&(1, 'a'))); }
fn p19() { let mut a = DefaultHasher::new(); for x in [1i32, 2] { x.hash(&mut a); } println!("{:x}", a.finish()); }
fn p20() { println!("{:x}", h(std::collections::BTreeMap::from([(1i32, 2i32)]))); }
fn p21() { println!("{:x}", h(())); }
fn p22() { fn go<H: Hasher>(x: &P, s: &mut H) { x.n.hash(s); s.write_u8(1); } let mut a = DefaultHasher::new(); go(&p(), &mut a); println!("{:x}", a.finish()); }
fn p23() { struct Id(String, u8); impl Hash for Id { fn hash<H: Hasher>(&self, state: &mut H) { self.0.hash(state); } } println!("{:x}", h(Id("a".into(), 1))); }
fn p24() { #[derive(Clone)] struct Name(String); impl PartialEq for Name { fn eq(&self, o: &Name) -> bool { self.0.eq_ignore_ascii_case(&o.0) } } impl Eq for Name {} impl Hash for Name { fn hash<H: Hasher>(&self, state: &mut H) { for b in self.0.bytes() { state.write_u8(b.to_ascii_lowercase()); } } } let mut m = std::collections::HashMap::new(); m.insert(Name("Abc".into()), 1); println!("{:?} {:?}", m.get(&Name("aBC".into())), m.get(&Name("x".into()))); }
fn p25() { struct Fnv(u64); impl Hasher for Fnv { fn finish(&self) -> u64 { self.0 } fn write(&mut self, b: &[u8]) { for x in b { self.0 = (self.0 ^ *x as u64).wrapping_mul(0x100000001b3); } } } let mut f = Fnv(0xcbf29ce484222325); "abc".hash(&mut f); 7u32.hash(&mut f); p().hash(&mut f); f.write_u8(3); println!("{:x}", f.finish()); }
fn p26() { println!("{:x}", h(std::collections::BTreeSet::from(["a", "b"]))); let mut m = std::collections::HashMap::new(); m.insert(std::collections::BTreeSet::from([1, 2]), "x"); println!("{:?}", m.get(&std::collections::BTreeSet::from([2, 1]))); }
fn p27() { let mut m = std::collections::HashSet::new(); m.insert(Box::new(3)); println!("{}", m.contains(&Box::new(3))); }
fn p28() { #[derive(Hash, PartialEq, Eq, Clone, Copy, Debug)] enum D { A = -1, B = 300 } println!("{:x} {:x}", h(D::A), h(D::B)); let mut m = std::collections::HashSet::new(); m.insert(D::B); println!("{:?}", m); }
fn p29() { println!("{:x} {:x}", h(std::sync::Arc::new("a".to_string())), h(std::rc::Rc::new(3i32))); }
fn main() { p0(); p1(); p2(); p3(); p4(); p5(); p6(); p7(); p8(); p9(); p10(); p11(); p12(); p13(); p14(); p15(); p16(); p17(); p18(); p19(); p20(); p21(); p22(); p23(); p24(); p25(); p26(); p27(); p28(); p29(); }
