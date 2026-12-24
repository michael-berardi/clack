// CL4005
// The same in a lock, through its guard
use std::sync::{Arc, Mutex}; use std::cell::RefCell; struct V { v: Vec<&'static str> } struct S { seen: Mutex<Vec<&'static str>> } struct R { r: RefCell<Vec<&'static str>> } impl S { fn add(&self, x: &'static str) { self.seen.lock().unwrap().push(x); } fn n(&self) -> usize { self.seen.lock().unwrap().len() } }  fn main() { let s = S { seen: Mutex::new(vec![]) }; let t = "abc".to_string(); { let mut g = s.seen.lock().unwrap(); g.push(&t); } std::thread::spawn(move || println!("{:?}", s.n())); }
