// CL4005
use std::sync::atomic::{AtomicUsize, Ordering};
static A: AtomicUsize = AtomicUsize::new(7);
fn st() -> &'static AtomicUsize { &A }
fn main() {
    let h = {
        let local = AtomicUsize::new(9);
        let mut v = st();
        println!("{}", v.load(Ordering::SeqCst));
        v = &local;
        std::thread::spawn(move || { println!("{}", v.load(Ordering::SeqCst)); })
    };
    h.join().unwrap();
}
