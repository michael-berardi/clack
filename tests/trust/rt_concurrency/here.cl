// A task on the thread that starts it, which `catch_unwind` may use: clack_std_task_here in clack_thread.c.
use std::sync::{Arc, Mutex};
use std::task::mpsc;
extern "C" { #[axiom] fn clack_std_task_here(); }
struct D(i64);
impl Drop for D { fn drop(&mut self) { println!("drop {} {}", self.0, std::thread::panicking()); } }
fn here() { unsafe { clack_std_task_here(); } }
fn fails(n: i64) -> i64 { let d = D(n); if n > 2 { panic!("big {}", n); } d.0 }
fn ended<T>(h: JoinHandle<T>) -> Result<T, String> { std::task::join(h) }
async fn main() {
    let me = std::thread::current().id();
    here(); println!("{:?}", ended(task::spawn(async move { std::thread::current().id() == me })));
    println!("{}", ended(task::spawn(async move { std::thread::current().id() == me })).unwrap());
    here(); println!("{:?}", ended(task::spawn(fails2(1))));
    here(); println!("{:?} {}", ended(task::spawn(fails2(3))), std::thread::panicking());
    // one inside of another, and one that fails while something else is kept
    let kept = D(100);
    here(); println!("{:?}", ended(task::spawn(async move { let d = D(7); here(); let r = ended(task::spawn(fails2(8))); println!("inner {:?}", r); let t = task::spawn(async move { 5 }); d.0 + t.await.unwrap() })));
    println!("kept {}", kept.0);
    // a lock it had is given back and marked, and its end of a channel is closed
    let m = Arc::new(Mutex::new(1)); let m2 = m.clone(); let (tx, mut rx) = mpsc::channel::<String>(4);
    here(); let r = ended(task::spawn(async move { let mut g = m2.lock().unwrap(); *g = 2; tx.send("sent".to_string()).await.unwrap(); if *g == 2 { panic!("with a lock"); } }));
    println!("{} {} {:?} {:?}", r.is_err(), m.is_poisoned(), rx.recv().await, rx.recv().await);
    // an end that comes back is the caller's
    here(); let (tx, mut rx) = ended(task::spawn(async move { mpsc::channel::<i64>(1) })).unwrap(); tx.send(9).await.unwrap(); println!("{:?}", rx.recv().await); drop(tx); println!("{:?}", rx.recv().await);
    // in an arm of select!, the other arm is not held up
    let (tx, mut rx) = mpsc::channel::<i64>(1);
    let got = select! { x = async move { here(); ended(task::spawn(async move { rx.recv().await })).unwrap() } => x, _ = async move { std::time::sleep_ms(20).await; tx.send(4).await.unwrap(); std::time::sleep_ms(60000).await } => None };
    println!("{:?}", got);
    let mut n = 0; for i in 0..20000 { here(); if ended(task::spawn(async move { let s = i.to_string(); s.len() as i64 })).unwrap() == 5 { n += 1; } } println!("{}", n);
}
async fn fails2(n: i64) -> i64 { fails(n) }
