// CL4005
use std::thread;
fn main() { let s = String::from("a"); let h = thread::spawn(|| println!("{}", s)); h.join().unwrap(); }
