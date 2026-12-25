use std::sync::{Arc, Mutex, Weak};
struct D { n: u64, seen: Arc<Mutex<u64>> }
impl Drop for D { fn drop(&mut self) { *self.seen.lock().unwrap() += self.n; } }
trait Job: Send + Sync { fn run(&self) -> u64; }
impl Job for D { fn run(&self) -> u64 { self.n } }
fn main() {
    let seen = Arc::new(Mutex::new(0u64)); let mut got = 0u64;
    for round in 0..300u64 {
        let a = Arc::new(D { n: 1, seen: seen.clone() }); let w: Weak<D> = Arc::downgrade(&a); let j: Arc<dyn Job> = a.clone(); let mut hs = Vec::new();
        for k in 0..4u64 {
            let (w, j, a) = (w.clone(), j.clone(), a.clone());
            hs.push(std::thread::spawn(move || {
                let mut n = 0; for _ in 0..50 { if let Some(x) = w.upgrade() { n += x.run(); } let w2 = Arc::downgrade(&a); drop(w2); }
                drop(j); let last = if k % 2 == 0 { Arc::into_inner(a).map(|d| d.n).unwrap_or(0) } else { Arc::try_unwrap(a).map(|d| d.n).unwrap_or(0) }; (n, last, w.upgrade().is_some())
            }));
        }
        drop(j); drop(a);
        for h in hs { let (n, _, _) = h.join().unwrap(); got += n; }
        assert!(w.upgrade().is_none()); assert_eq!(w.strong_count(), 0); assert_eq!(*seen.lock().unwrap(), round + 1);
        let mut m = Arc::new(round); let h = { let m2 = m.clone(); std::thread::spawn(move || *m2) }; *Arc::make_mut(&mut m) += 1; let was = h.join().unwrap(); assert_eq!(was + 1, *m); assert!(Arc::get_mut(&mut m).is_some());
    }
    println!("{} {}", *seen.lock().unwrap(), got);
}
