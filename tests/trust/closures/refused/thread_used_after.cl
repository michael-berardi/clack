// CL4003
use std::thread;
fn main() { let s = String::from("a"); let h = thread::spawn(move || println!("{}", s)); println!("{}", s); h.join().unwrap(); }
