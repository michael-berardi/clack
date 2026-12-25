// CL4005
use std::sync::atomic::{AtomicUsize, Ordering};
struct D { n: AtomicUsize }
impl D { fn go(&'static self) { std::thread::spawn(move || { println!("{}", self.n.load(Ordering::SeqCst)); }); } }
fn main() { let d = D { n: AtomicUsize::new(1) }; d.go(); }
