// CL4005
use std::thread;
struct R<'a> { v: &'a Vec<i64> }
fn main() { let v = vec![1]; let r = R { v: &v }; let h = thread::spawn(move || println!("{}", r.v.len())); h.join().unwrap(); }
