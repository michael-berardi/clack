// CL4005
use std::sync::atomic::{AtomicUsize, Ordering};
struct Guard<'a>(&'a AtomicUsize);
fn admit(active: &AtomicUsize) -> Option<Guard<'_>> { Some(Guard(active)) }
fn main() {
    let local = AtomicUsize::new(3);
    let Some(guard) = admit(&local) else { return; };
    std::thread::spawn(move || { println!("{}", guard.0.load(Ordering::SeqCst)); }).join().unwrap();
}
