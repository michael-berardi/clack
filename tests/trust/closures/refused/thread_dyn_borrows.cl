// CL4005
use std::thread;
fn main() { let s = String::from("a"); let f: Box<dyn Fn() + Send> = Box::new(|| println!("{}", s)); let h = thread::spawn(f); h.join().unwrap(); }
