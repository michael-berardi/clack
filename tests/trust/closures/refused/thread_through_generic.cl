// CL4005
use std::thread;
fn run<F: FnOnce() + Send + 'static>(f: F) { thread::spawn(f).join().unwrap(); }
fn main() { let v = vec![1, 2]; let r = &v; run(move || println!("{}", r.len())); }
