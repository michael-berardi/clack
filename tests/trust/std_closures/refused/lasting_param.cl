// CL4005
use std::sync::atomic::{AtomicUsize, Ordering}; use std::thread;
static N: AtomicUsize = AtomicUsize::new(0);
struct G<'a>(&'a AtomicUsize);
impl Drop for G<'_> { fn drop(&mut self) { self.0.fetch_sub(1, Ordering::SeqCst); } }
fn admit(a: &AtomicUsize) -> Option<G<'_>> { a.fetch_add(1, Ordering::SeqCst); Some(G(a)) }
struct D { n: AtomicUsize }
static DD: D = D { n: AtomicUsize::new(0) }; fn go(r: &'static AtomicUsize) { thread::spawn(move || { r.load(Ordering::SeqCst); }); } fn main() { let m = AtomicUsize::new(0); go(&m); }
