// CL4005
use std::sync::Mutex;
fn main() { let r; { let m = Mutex::new(vec![vec![3i64]]); let g = m.lock().unwrap(); r = g.first(); } println!("{:?}", r); }
