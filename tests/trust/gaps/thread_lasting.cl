use std::sync::atomic::{AtomicUsize, Ordering};
static ACTIVE: AtomicUsize = AtomicUsize::new(0);
struct Guard<'a>(&'a AtomicUsize);
impl Drop for Guard<'_> { fn drop(&mut self) { self.0.fetch_sub(1, Ordering::SeqCst); println!("freed"); } }
fn admit(active: &AtomicUsize, limit: usize) -> Option<Guard<'_>> {
    if active.fetch_add(1, Ordering::SeqCst) >= limit { active.fetch_sub(1, Ordering::SeqCst); return None; }
    Some(Guard(active))
}
struct D { n: AtomicUsize }
impl D {
    const fn new() -> Self { Self { n: AtomicUsize::new(5) } }
    fn go(&'static self) { std::thread::Builder::new().name("x".into()).spawn(move || { self.n.fetch_add(1, Ordering::SeqCst); println!("in {}", self.n.load(Ordering::SeqCst)); }).unwrap().join().unwrap(); }
}
static DD: D = D::new();
fn main() {
    let Some(guard) = admit(&ACTIVE, 1) else { return; };
    let h = std::thread::spawn(move || { let _g = guard; println!("held {}", ACTIVE.load(Ordering::SeqCst)); });
    h.join().unwrap();
    println!("{}", ACTIVE.load(Ordering::SeqCst));
    match admit(&ACTIVE, 1) { Some(g) => { std::thread::spawn(move || { let _g = g; }).join().unwrap(); } None => println!("none") }
    DD.go(); DD.go();
}
