// A closure has only the parts it uses of what is around it, and one may be given by a block.
mod k1 {
struct D(i32, String); impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } } pub fn main() { let mut d = D(1, "x".into()); let c = move || d.0 + 1; println!("{}", c()); d.0 = 5; println!("{} {}", d.0, d.1); }
}
mod k2 {
struct P { n: i32, s: String } pub fn main() { let p = P { n: 1, s: "a".into() }; let c = move || p.n * 2; println!("{} {}", c(), p.s); let q = P { n: 3, s: "b".into() }; let f = move || q.s.len(); println!("{} {}", f(), q.n); }
}
mod k3 {
struct P { n: i32, s: String } pub fn main() { let p = P { n: 1, s: "a".into() }; let c = || { let t = p.s; t.len() }; println!("{}", c()); println!("{}", p.n); }
}
mod k4 {
struct P { n: Vec<i32>, s: String } pub fn main() { let mut p = P { n: vec![1], s: "a".into() }; { let mut c = || p.n.push(2); println!("{}", p.s); c(); } println!("{:?}", p.n); let r = &p.s; let mut e = || p.n.push(3); e(); println!("{} {:?}", r, p.n); }
}
mod k5 {
use std::thread; struct P { n: i32, s: String, t: (u8, u8) } pub fn main() { let p = P { n: 1, s: "a".into(), t: (1, 2) }; let h = thread::spawn(move || p.n + p.t.1 as i32); println!("{}", h.join().unwrap()); println!("{} {}", p.s, p.t.0); }
}
mod k6 {
struct A { n: i32, v: Vec<i32> } impl A { fn go(&mut self) -> i32 { let c = move |x: i32| x + 1; let k = self.n; let mut s = 0; self.v.iter().for_each(|x| s += x + k); self.v.retain(|x| *x > self.n); let v = &mut self.v; let n = &self.n; v.iter_mut().for_each(|x| *x += *n); c(s) } } pub fn main() { let mut a = A { n: 1, v: vec![1, 2, 3] }; println!("{} {:?}", a.go(), a.v); }
}
mod k7 {
pub fn main() { let t = (1, "x".to_string()); let f: Box<dyn Fn() -> i32> = Box::new(move || t.0); println!("{} {}", f(), t.1); let u = (String::from("a"), String::from("b")); let g = move || u.0.len(); println!("{} {}", g(), u.1); }
}
mod l1 {
use std::thread; struct P { n: i32, s: String } pub fn main() { let p = P { n: 1, s: "a".into() }; let v: Vec<i32> = vec![1, 2].into_iter().map({ let n = p.n; move |x| x + n }).collect(); println!("{:?}", v); let h = thread::spawn({ let s = p.s.clone(); move || s.len() }); println!("{} {}", h.join().unwrap(), p.s); let c = { let n = p.n; move |x: i32| x + n }; println!("{} {}", c(1), c(2)); let b: Box<dyn Fn(i32) -> i32> = Box::new({ let n = p.n; move |x| x + n }); println!("{}", b(4)); }
}
mod l2 {
fn go<F: Fn(i32) -> i32>(f: F) -> i32 { f(3) } fn mk(k: i32) -> impl Fn(i32) -> i32 { let q = (k, 1); { let a = q.0; move |x| x * a } } pub fn main() { let p = (2, String::from("x")); println!("{}", go({ let n = p.0; move |x| x + n })); println!("{} {}", mk(4)(2), p.1); let mut v = vec![3, 1, 2]; v.sort_by_key({ let n = p.0; move |x| (*x - n).abs() }); println!("{:?}", v); println!("{:?}", Some(1).map({ let n = p.0; move |x: i32| x + n })); v.retain({ let n = p.0; move |x| *x != n }); println!("{:?}", v); v.iter().for_each({ let n = p.0; move |x| println!("{}", x + n) }); }
}
mod l3 {
pub fn main() { let mut n = 0; { let mut c = { let r = &mut n; move |x: i32| { *r += x; *r } }; c(1); println!("{}", c(2)); } println!("{}", n); let names = vec!["a".to_string()]; let f = { let names = &names; move |i: usize| names[i].len() }; println!("{} {:?}", f(0), names); }
}
mod m1 {
struct S { a: Vec<i32>, b: String, c: (i32, String) } impl S { fn go(&mut self) -> usize { let mut f: Box<dyn FnMut(i32)> = Box::new(|x| self.a.push(x)); println!("{}", self.b); f(3); f(4); drop(f); let mut g = |s: &str| self.c.1.push_str(s); g("x"); println!("{}", self.b.len()); g("y"); self.c.0 += 1; self.a.len() } } pub fn main() { let mut s = S { a: vec![], b: "b".into(), c: (1, "c".into()) }; println!("{} {:?} {:?}", s.go(), s.a, s.c); }
}
mod m2 {
use std::collections::HashMap; struct A { m: HashMap<String, i32>, n: i32, log: Vec<String> } impl A { fn at(&mut self, k: &str) -> i32 { let n = self.n; let log = &mut self.log; *self.m.entry(k.to_string()).or_insert_with(|| { log.push(k.to_string()); n + 1 }) } fn all(&mut self) -> i32 { let mut t = 0; self.m.iter().for_each(|(k, v)| { self.log.push(k.clone()); t += v * self.n; }); t } } pub fn main() { let mut a = A { m: HashMap::new(), n: 2, log: vec![] }; println!("{} {} {}", a.at("x"), a.at("x"), a.all()); println!("{:?}", a.log); }
}
mod m3 {
struct D(String); impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } } struct T { d: D, e: D, n: i32 } pub fn main() { let t = T { d: D("d".into()), e: D("e".into()), n: 4 }; { let f = move || t.d.0.len(); println!("{}", f()); } println!("after"); println!("{} {}", t.e.0, t.n); let b: Box<dyn Fn() -> usize> = { let q = T { d: D("qd".into()), e: D("qe".into()), n: 1 }; Box::new(move || q.d.0.len() + q.n as usize) }; println!("made"); println!("{}", b()); }
}
mod m4 {
use std::sync::{Arc, Mutex}; use std::thread; struct Cfg { name: String, out: Arc<Mutex<Vec<String>>>, n: usize } pub fn main() { let c = Cfg { name: "n".into(), out: Arc::new(Mutex::new(vec![])), n: 2 }; let hs: Vec<_> = (0..c.n).map(|i| { let out = c.out.clone(); let name = c.name.clone(); thread::spawn(move || out.lock().unwrap().push(format!("{}{}", name, i))) }).collect(); for h in hs { h.join().unwrap(); } let h = thread::spawn(move || c.name.len()); println!("{}", h.join().unwrap()); let mut v = c.out.lock().unwrap().clone(); v.sort(); println!("{:?} {}", v, c.n); }
}
mod m5 {
#[derive(Clone, Copy, Debug)] struct V { x: f32, y: f32 } struct B { p: V, v: V, tag: String } fn run(f: &mut dyn FnMut(f32) -> f32) -> f32 { f(0.5) + f(1.0) } pub fn main() { let mut b = B { p: V { x: 0.0, y: 0.0 }, v: V { x: 1.0, y: 2.0 }, tag: "t".into() }; let r = { let t = &b.tag; let s = run(&mut |d| { b.p.x += b.v.x * d; b.p.x }); println!("{}", t); s }; println!("{} {:?} {}", r, b.p, b.v.y); let f = move |k: f32| { b.v.x = k; b.v.x + b.v.y }; let mut f = f; println!("{} {:?}", f(9.0), b.v); }
}
mod m6 {
struct P { a: String, b: String } fn eat(f: impl FnOnce() -> String) -> String { f() } fn mk(p: P) -> (Box<dyn Fn() -> String>, String) { let f = Box::new(move || p.a.clone() + "!"); (f, p.b) } pub fn main() { let p = P { a: "a".into(), b: "b".into() }; println!("{}", eat(|| p.a)); println!("{}", p.b); let (f, b) = mk(P { a: "c".into(), b: "d".into() }); println!("{}{}{}", f(), b, f()); let q = P { a: "e".into(), b: "f".into() }; let g = || format!("{}{}", q.a, q.b); println!("{} {}", g(), eat(g)); println!("{}", q.a); }
}
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
fn main() { k1::main(); k2::main(); k3::main(); k4::main(); k5::main(); k6::main(); k7::main(); l1::main(); l2::main(); l3::main(); m1::main(); m2::main(); m3::main(); m4::main(); m5::main(); m6::main(); }
