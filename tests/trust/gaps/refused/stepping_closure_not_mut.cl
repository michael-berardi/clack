// CL3008
// A closure that steps an iterator changes it, so it needs `let mut`
use std::sync::Mutex;
fn main() { let _m = Mutex::new(1); let v = vec![1]; let mut it = v.iter(); let two = || it.next(); println!("{:?}", two()); }
