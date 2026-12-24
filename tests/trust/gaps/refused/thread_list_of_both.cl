// CL4005
use std::sync::atomic::{AtomicUsize, Ordering};
static A: AtomicUsize = AtomicUsize::new(7);
fn st() -> &'static AtomicUsize { &A }
fn main() {
    let h = {
        let local = AtomicUsize::new(9);
        let mut v = Vec::new();
        v.push(st());
        v.push(&local);
        std::thread::spawn(move || { println!("{}", v[1].load(Ordering::SeqCst)); })
    };
    h.join().unwrap();
}
