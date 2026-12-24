// CL4005
use std::sync::atomic::{AtomicUsize, Ordering};
struct D { n: AtomicUsize }
fn run<F: FnOnce() + Send + 'static>(f: F) { std::thread::Builder::new().name("t".into()).spawn(move || f()).unwrap().join().unwrap(); }
fn main() {
    let d = D { n: AtomicUsize::new(1) };
    let r = &d;
    run(move || { println!("{}", r.n.load(Ordering::SeqCst)); });
}
