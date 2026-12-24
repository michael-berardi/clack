// CL4005
// Taken out of the field again before the thread has it
use std::sync::{Arc, Mutex}; use std::cell::RefCell; struct V { v: Vec<&'static str> } struct S { seen: Mutex<Vec<&'static str>> } struct R { r: RefCell<Vec<&'static str>> } impl S { fn add(&self, x: &'static str) { self.seen.lock().unwrap().push(x); } fn n(&self) -> usize { self.seen.lock().unwrap().len() } }  struct K<'a> { a: &'a str, v: Vec<&'static str> } fn main() { let t = "abc".to_string(); let mut k = K { a: &t, v: vec![] }; k.v.push(&t); let v = k.v; std::thread::spawn(move || println!("{:?}", v)); }
