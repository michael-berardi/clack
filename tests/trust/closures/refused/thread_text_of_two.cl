// CL4005
use std::thread;
fn go(s: &str, b: bool) { let t = if b { "x" } else { s }; thread::spawn(move || println!("{}", t)).join().unwrap(); }
fn main() { let o = String::from("q"); go(&o, false); }
