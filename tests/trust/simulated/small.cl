use std::sync::{Arc, Mutex, RwLock, Condvar, mpsc};
use std::sync::atomic::{AtomicI64, AtomicBool, Ordering};
use std::thread;
use std::time::Duration;

fn main() {}

// three writers and a reader of one number
#[test(simulated)]
fn t_atoms() {
    let n = Arc::new(AtomicI64::new(0));
    let k = Arc::new(AtomicI64::new(0));
    let mut hs = Vec::new();
    for i in 0..2 {
        let n = Arc::clone(&n); let k = Arc::clone(&k);
        hs.push(thread::spawn(move || { let v = n.load(Ordering::SeqCst); n.store(v * 2 + i + 1, Ordering::SeqCst); k.fetch_add(v, Ordering::SeqCst); }));
    }
    let seen = k.load(Ordering::SeqCst);
    for h in hs { h.join().unwrap(); }
    println!("atoms {} {} {}", n.load(Ordering::SeqCst), k.load(Ordering::SeqCst), seen);
}
#[test(simulated)]
fn t_locks() {
    let m = Arc::new(Mutex::new(Vec::<i64>::new()));
    let r = Arc::new(RwLock::new(0i64));
    let mut hs = Vec::new();
    for i in 0..2 {
        let m = Arc::clone(&m); let r = Arc::clone(&r);
        hs.push(thread::spawn(move || {
            let seen = *r.read().unwrap();
            m.lock().unwrap().push(i * 10 + seen);
            *r.write().unwrap() += 1;
        }));
    }
    m.lock().unwrap().push(99);
    for h in hs { h.join().unwrap(); }
    println!("locks {:?} {}", *m.lock().unwrap(), *r.read().unwrap());
}
#[test(simulated)]
fn t_try() {
    let m = Arc::new(Mutex::new(0i64));
    let m2 = Arc::clone(&m);
    let h = thread::spawn(move || { let mut g = m2.lock().unwrap(); *g += 1; *g += 1; });
    let a = match m.try_lock() { Ok(g) => *g, Err(_) => -1 };
    let b = match m.try_lock() { Ok(g) => *g, Err(_) => -1 };
    h.join().unwrap();
    println!("try {} {}", a, b);
}
#[test(simulated)]
fn t_cond() {
    let p = Arc::new((Mutex::new(0i64), Condvar::new()));
    let mut hs = Vec::new();
    for i in 0..2 {
        let p = Arc::clone(&p);
        hs.push(thread::spawn(move || {
            let (m, c) = &*p;
            let mut g = m.lock().unwrap();
            while *g == 0 { g = c.wait(g).unwrap(); }
            *g = *g * 3 + i;
        }));
    }
    { let (m, c) = &*p; *m.lock().unwrap() = 1; c.notify_one(); c.notify_all(); }
    for h in hs { h.join().unwrap(); }
    println!("cond {}", *p.0.lock().unwrap());
}
#[test(simulated)]
fn t_chan() {
    let (tx, rx) = mpsc::channel::<i64>();
    let tx2 = tx.clone();
    let h = thread::spawn(move || { tx.send(1).unwrap(); tx.send(2).unwrap(); });
    let k = thread::spawn(move || { tx2.send(3).unwrap(); });
    let mut got = Vec::new();
    while let Ok(v) = rx.recv() { got.push(v); }
    h.join().unwrap(); k.join().unwrap();
    println!("chan {:?}", got);
}
#[test(simulated)]
fn t_timed() {
    let p = Arc::new((Mutex::new(false), Condvar::new()));
    let p2 = Arc::clone(&p);
    let h = thread::spawn(move || { thread::sleep(Duration::from_millis(5)); *p2.0.lock().unwrap() = true; p2.1.notify_one(); });
    let g = p.0.lock().unwrap();
    let (g, r) = p.1.wait_timeout(g, Duration::from_millis(5)).unwrap();
    println!("timed {} {}", *g, r.timed_out());
    drop(g);
    h.join().unwrap();
}
struct Loud { log: Arc<Mutex<Vec<i64>>>, who: i64 }
impl Drop for Loud { fn drop(&mut self) { self.log.lock().unwrap().push(self.who); } }
#[test(simulated)]
fn t_arc() {
    let log = Arc::new(Mutex::new(Vec::<i64>::new()));
    let a = Arc::new(Loud { log: Arc::clone(&log), who: 7 });
    let b = Arc::clone(&a);
    let log2 = Arc::clone(&log);
    let h = thread::spawn(move || { log2.lock().unwrap().push(1); drop(b); log2.lock().unwrap().push(2); });
    let n = Arc::strong_count(&a);
    drop(a);
    log.lock().unwrap().push(3);
    h.join().unwrap();
    println!("arc {} {:?}", n, *log.lock().unwrap());
}
// a task that main does not wait for
#[test(simulated)]
fn t_late() {
    let n = Arc::new(AtomicI64::new(0));
    let n2 = Arc::clone(&n);
    let _h = thread::spawn(move || { n2.store(5, Ordering::SeqCst); });
    println!("late {}", n.load(Ordering::SeqCst));
}
#[test(simulated)]
fn t_stop() {
    let stop = Arc::new(AtomicBool::new(false));
    let s2 = Arc::clone(&stop);
    let n = Arc::new(AtomicI64::new(0));
    let n2 = Arc::clone(&n);
    let h = thread::spawn(move || { for _ in 0..3 { if s2.load(Ordering::SeqCst) { break; } n2.fetch_add(1, Ordering::SeqCst); } });
    stop.store(true, Ordering::SeqCst);
    let f = h.is_finished();
    h.join().unwrap();
    println!("stop {} {}", n.load(Ordering::SeqCst), f);
}
