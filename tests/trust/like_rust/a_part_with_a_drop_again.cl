// The other fields stay, and a field can be filled again.
use std::sync::{Arc, Mutex}; struct E { q: Arc<Mutex<Vec<i32>>> } impl E { fn run(self, n: i32) { self.q.lock().unwrap().push(n); } fn new(q: &Arc<Mutex<Vec<i32>>>) -> E { E { q: q.clone() } } } struct W { e: E, f: E, n: i32 }
fn k1() { let q = Arc::new(Mutex::new(Vec::new())); let mut w = W { e: E::new(&q), f: E::new(&q), n: 1 }; w.e.run(1); w.f.run(2); println!("{}", w.n); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn k2() { let q = Arc::new(Mutex::new(Vec::new())); let mut w = W { e: E::new(&q), f: E::new(&q), n: 1 }; w.e.run(1); w.e = E::new(&q); w.e.run(2); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn k4() { let q = Arc::new(Mutex::new(Vec::new())); let mut w = W { e: E::new(&q), f: E::new(&q), n: 1 }; if w.n == 1 { w.e.run(1); } else { w.e.run(2); } println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn k7() { let q = Arc::new(Mutex::new(Vec::new())); let mut w = W { e: E::new(&q), f: E::new(&q), n: 1 }; for i in 0..2 { w.e.run(i); w.e = E::new(&q); } println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn k8() { let q = Arc::new(Mutex::new(Vec::new())); let mut w = W { e: E::new(&q), f: E::new(&q), n: 1 }; let W { e, f, .. } = w; e.run(1); f.run(2); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn k10() { let q = Arc::new(Mutex::new(Vec::new())); let mut w = W { e: E::new(&q), f: E::new(&q), n: 1 }; let old = std::mem::replace(&mut w.e, E::new(&q)); old.run(1); w.e.run(2); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn k11() { let q = Arc::new(Mutex::new(Vec::new())); let mut w = W { e: E::new(&q), f: E::new(&q), n: 1 }; let a = Some(w.e); if let Some(e) = a { e.run(1); } println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn k12() { let q = Arc::new(Mutex::new(Vec::new())); let mut w = W { e: E::new(&q), f: E::new(&q), n: 1 }; let g = move || { w.e.run(1); w.n }; println!("{}", g()); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn main() { k1(); k2(); k4(); k7(); k8(); k10(); k11(); k12(); }
