// The same in what a thread or a boxed closure takes along.
use std::sync::{Arc, Mutex}; struct E { q: Arc<Mutex<Vec<i32>>> } impl E { fn run(self, n: i32) { self.q.lock().unwrap().push(n); } fn look(&self) { self.q.lock().unwrap().push(9); } } fn serve(l: E, n: i32) { l.q.lock().unwrap().push(n); }
fn h1() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; std::thread::spawn(move || e.run(5)).join().unwrap(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn h2() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; std::thread::spawn(move || serve(e, 5)).join().unwrap(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn h4() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; std::thread::spawn(move || { let f = e; f.run(5); }).join().unwrap(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn h5() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; std::thread::spawn(move || e.look()).join().unwrap(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn h6() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; std::thread::Builder::new().spawn(move || serve(e, 5)).unwrap().join().unwrap(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn h7() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; std::thread::Builder::new().spawn(move || e.look()).unwrap().join().unwrap(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn h8() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; let f = move || e.run(5); f(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn h9() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; let f: Box<dyn FnOnce() + Send> = Box::new(move || e.run(5)); f(); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn h10() { let q = Arc::new(Mutex::new(Vec::new())); let e = E { q: q.clone() }; std::thread::scope(|s| { s.spawn(move || e.run(5)); }); println!("{:?} {}", q.lock().unwrap(), Arc::strong_count(&q)); }
fn main() { h1(); h2(); h4(); h5(); h6(); h7(); h8(); h9(); h10(); }
