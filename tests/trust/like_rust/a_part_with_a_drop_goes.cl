// What has a `drop` (an Arc is that, too) is moved out of a field, a tuple, a list or a box: it was copied with all that is in it, and what was written there was lost.
use std::sync::{Arc, Mutex}; struct E { q: Arc<Mutex<Vec<i32>>> } impl E { fn run(self, n: i32) { self.q.lock().unwrap().push(n); } fn me(self) -> E { self } } fn serve(l: E, n: i32) { l.q.lock().unwrap().push(n); } struct W { e: E, n: i32 } impl W { fn a(self) { self.e.run(1); } fn b(self) { serve(self.e, 1); } fn c(self) { let x = self.e; x.run(1); } fn d(self) -> E { self.e } fn f(self) -> Option<E> { Some(self.e) } fn g(self) -> Arc<Mutex<Vec<i32>>> { self.e.q } fn h(self) -> E { self.e.me() } }
fn m1() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; w.a(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m2() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; w.b(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m3() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; w.c(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m4() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; w.d().run(1); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m5() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; w.f().unwrap().run(1); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m6() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; w.g().lock().unwrap().push(1); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m7() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; w.h().run(1); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m8() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; w.e.run(1); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m9() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; serve(w.e, 1); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m10() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; let t = (w.e, 2); t.0.run(1); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m11() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; let x = w.e; x.run(1); let y = w.n; println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m13() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; let v = vec![w.e]; for e in v { e.run(1); } println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m14() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; for e in [w.e] { e.run(1); } println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn m15() { let q = Arc::new(Mutex::new(Vec::new())); let w = W { e: E { q: q.clone() }, n: 1 }; match w { W { e, .. } => e.run(1) } println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn main() { m1(); m2(); m3(); m4(); m5(); m6(); m7(); m8(); m9(); m10(); m11(); m13(); m14(); m15(); }
