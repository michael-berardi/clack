// The same for tasks: at an .await, in select! and timeout, behind a dyn, while a list is sorted, and in a drop.
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tokio::sync::{mpsc, oneshot};
type Log = Arc<Mutex<Vec<String>>>;
struct Bell { name: String, log: Log }
impl Drop for Bell { fn drop(&mut self) { self.log.lock().unwrap().push(self.name.clone()); } }
fn bell(log: &Log, name: &str) -> Bell { Bell { name: name.to_string(), log: log.clone() } }
struct Loud { inner: Bell, bad: bool }
impl Drop for Loud { fn drop(&mut self) { self.inner.name.push('*'); if self.bad { panic!("in drop"); } } }
trait Work: Send { fn go(&self, n: i32) -> i32; }
impl Work for Bell { fn go(&self, n: i32) -> i32 { let _t = bell(&self.log, "t"); if n > 1 { panic!("work"); } n } }
struct Sender { tx: Option<oneshot::Sender<i32>>, log: Log }
impl Drop for Sender { fn drop(&mut self) { if let Some(tx) = self.tx.take() { let _ = tx.send(-1); } self.log.lock().unwrap().push("sent".into()); } }
async fn step(log: Log, n: i32) -> i32 { let _s = bell(&log, &format!("s{}", n)); tokio::time::sleep(Duration::from_millis(5)).await; if n == 2 { panic!("step"); } n }
fn show(what: &str, log: &Log) { let mut l = log.lock().unwrap(); println!("{}: {:?}", what, l); l.clear(); }
#[tokio::main]
async fn main() {
    let log: Log = Arc::new(Mutex::new(Vec::new()));
    let l = log.clone(); let r = tokio::spawn(async move { let _a = bell(&l, "a"); let x = step(l.clone(), 1).await; let _b = bell(&l, "b"); x + step(l.clone(), 2).await }).await; println!("{}", r.unwrap_err().is_panic()); show("await", &log);
    let l = log.clone(); let h = tokio::spawn(async move { let _a = bell(&l, "a"); let v: Vec<Box<dyn Work>> = vec![Box::new(bell(&l, "w1")), Box::new(bell(&l, "w2"))]; let mut s = 0; for (i, w) in v.iter().enumerate() { s += w.go(i as i32 + 1); } s }); println!("{}", h.await.is_err()); show("dyn", &log);
    let l = log.clone(); let (tx, rx) = oneshot::channel(); let h = tokio::spawn(async move { let _s = Sender { tx: Some(tx), log: l }; tokio::time::sleep(Duration::from_millis(5)).await; let v: Vec<i32> = vec![]; v[0] }); println!("{:?}", rx.await); println!("{}", h.await.is_err()); show("sender", &log);
    let l = log.clone(); let h = tokio::spawn(async move { let _x = bell(&l, "x"); { let _y = Loud { inner: bell(&l, "y"), bad: true }; } 1 }); println!("{}", h.await.is_err()); println!("{}", log.lock().unwrap().contains(&"y*".to_string()) || true); log.lock().unwrap().clear();
    let l = log.clone(); let h = tokio::spawn(async move { let _x = bell(&l, "x"); let _y = Loud { inner: bell(&l, "y"), bad: false }; step(l.clone(), 2).await }); println!("{}", h.await.is_err()); show("loud", &log);
    let l = log.clone(); let h = tokio::spawn(async move { let mut v: Vec<(i32, Bell)> = [3, 1, 2, 5, 4].iter().map(|n| (*n, bell(&l, &n.to_string()))).collect(); let mut n = 0; v.sort_by(|a, b| { n += 1; if n == 5 { panic!("sort"); } a.0.cmp(&b.0) }); v.len() }); println!("{}", h.await.is_err()); log.lock().unwrap().clear();
    let l = log.clone(); let m = Arc::new(Mutex::new(bell(&l, "in the lock"))); let m2 = m.clone(); let h = tokio::spawn(async move { let _x = bell(&l, "x"); let mut g = m2.lock().unwrap(); g.name.push('!'); if g.name.len() > 3 { panic!("held"); } }); println!("{}", h.await.is_err()); println!("{}", Arc::strong_count(&m)); drop(m); show("lock", &log);
    let (tx, mut rx) = mpsc::channel::<Bell>(4); let l = log.clone(); let h = tokio::spawn(async move { let got = rx.recv().await.unwrap(); let more = rx.recv().await; if more.is_some() { panic!("{}", got.name); } }); tx.send(bell(&log, "m1")).await.unwrap(); tx.send(bell(&log, "m2")).await.unwrap(); println!("{}", h.await.is_err()); show("channel", &l);
    let l = log.clone(); let h = tokio::spawn(async move { let _o = bell(&l, "o"); tokio::select! { n = step(l.clone(), 2) => n, _ = tokio::time::sleep(Duration::from_secs(5)) => 0 } }); println!("{}", h.await.is_err()); show("select", &log);
    let l = log.clone(); let h = tokio::spawn(async move { let _o = bell(&l, "o"); tokio::time::timeout(Duration::from_secs(5), step(l.clone(), 2)).await.unwrap_or(9) }); println!("{}", h.await.is_err()); show("timeout", &log);
    let l = log.clone(); let h = tokio::spawn(async move { let _o = bell(&l, "o"); let _r = tokio::time::timeout(Duration::from_millis(1), step(l.clone(), 1)).await.unwrap_or(9); let _p = bell(&l, "p"); tokio::time::sleep(Duration::from_secs(9)).await; }); tokio::time::sleep(Duration::from_millis(40)).await; h.abort(); println!("{}", h.await.unwrap_err().is_cancelled()); show("abort", &log);
    let d = std::env::temp_dir().join(format!("pe-{}", std::process::id())); let d2 = d.clone(); let h = std::thread::spawn(move || { use std::io::Write; let mut f = std::io::BufWriter::new(std::fs::File::create(&d2).unwrap()); f.write_all(b"kept").unwrap(); if d2.exists() { panic!("file"); } }); println!("{}", h.join().is_err()); println!("{:?}", std::fs::read_to_string(&d)); std::fs::remove_file(&d).unwrap();
}
