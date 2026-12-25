use std::sync::{Arc, Mutex};
use std::sync::atomic::{AtomicI64, Ordering};
use tokio::time::{sleep, advance, Duration, Instant};
fn main() {}
#[tokio::test(start_paused = true)]
async fn moves() { let t = Instant::now(); advance(Duration::from_secs(9)).await; assert_eq!(t.elapsed().as_secs(), 9); }
#[tokio::test]
async fn not_paused() { advance(Duration::from_secs(9)).await; }
#[test(simulated)]
fn same() {
    let log = Arc::new(Mutex::new(Vec::<i64>::new()));
    let n = Arc::new(AtomicI64::new(0));
    let mut hs = Vec::new();
    for i in 0..4 { let log = Arc::clone(&log); let n = Arc::clone(&n); hs.push(std::thread::spawn(move || { for _ in 0..5 { let k = n.fetch_add(1, Ordering::SeqCst); log.lock().unwrap().push(i * 100 + k); } })); }
    for h in hs { h.join().unwrap(); }
    println!("{:?} {:?}", log.lock().unwrap(), std::time::SystemTime::now());
}
#[test(simulated)]
fn spins() {
    let n = Arc::new(AtomicI64::new(0)); let m = Arc::clone(&n);
    let h = std::thread::spawn(move || { while m.load(Ordering::SeqCst) == 0 { std::hint::spin_loop(); } });
    n.store(1, Ordering::SeqCst);
    h.join().unwrap();
}
#[test(simulated)]
fn spins_hot() {
    let n = Arc::new(AtomicI64::new(0)); let m = Arc::clone(&n);
    let h = std::thread::spawn(move || { while m.load(Ordering::SeqCst) == 0 { } });
    n.store(1, Ordering::SeqCst);
    h.join().unwrap();
}
#[test(simulated)]
fn by_clock() { let t = std::time::Instant::now(); while t.elapsed().as_millis() < 50 {} }
