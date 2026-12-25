use std::sync::{Arc, Mutex};
use std::sync::atomic::{AtomicI64, Ordering};
use std::thread;

fn main() {}

#[test(simulated)]
fn counts() {
    let n = Arc::new(AtomicI64::new(0));
    let m = Arc::new(Mutex::new(0i64));
    let mut hs = Vec::new();
    for _ in 0..2 {
        let n = Arc::clone(&n);
        let m = Arc::clone(&m);
        hs.push(thread::spawn(move || {
            let v = n.load(Ordering::SeqCst);
            n.store(v + 1, Ordering::SeqCst);
            *m.lock().unwrap() += 1;
        }));
    }
    for h in hs { h.join().unwrap(); }
    assert_eq!(n.load(Ordering::SeqCst), 2);
}

#[test(simulated)]
fn hour() {
    let t = std::time::Instant::now();
    for _ in 0..60 { thread::sleep(std::time::Duration::from_secs(60)); }
    assert_eq!(t.elapsed().as_secs(), 3600);
}

#[test(simulated)]
fn locks() {
    let a = Arc::new(Mutex::new(1i64));
    let b = Arc::new(Mutex::new(2i64));
    let (a2, b2) = (Arc::clone(&a), Arc::clone(&b));
    let h = thread::spawn(move || {
        let x = a2.lock().unwrap();
        let y = b2.lock().unwrap();
        println!("{}", *x + *y);
    });
    {
        let y = b.lock().unwrap();
        let x = a.lock().unwrap();
        println!("{}", *x + *y);
    }
    h.join().unwrap();
}
