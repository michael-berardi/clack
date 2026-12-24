// CL4005
use std::thread;
fn go(s: &str) { let h = thread::spawn(move || println!("{}", s)); h.join().unwrap(); }
fn main() { let t = String::from("a"); go(&t); }
