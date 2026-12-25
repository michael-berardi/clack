// What the arms of join! and select! use of the function around them, and what they take. What this prints is what rustc and tokio print.
use std::cell::RefCell;
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tokio::sync::{broadcast, mpsc, oneshot, watch};
use tokio::time::sleep;
struct Loud(&'static str);
impl Drop for Loud { fn drop(&mut self) { println!("drop {}", self.0); } }
struct Two { a: mpsc::Receiver<i64>, b: mpsc::Receiver<i64>, seen: Vec<i64> }
impl Two {
    async fn next(&mut self) -> Option<i64> {
        tokio::select! { biased;
            x = self.a.recv() => { if let Some(x) = x { self.seen.push(x); } x }
            y = self.b.recv() => { if let Some(y) = y { self.seen.push(-y); } y }
        }
    }
}
async fn fill(v: &mut Vec<i64>, n: i64) -> usize { sleep(Duration::from_millis(5)).await; v.push(n); v.len() }
async fn look(l: &Loud) -> usize { sleep(Duration::from_millis(5)).await; l.0.len() }
async fn eat(l: Loud) -> usize { sleep(Duration::from_millis(5)).await; l.0.len() }
struct Holds<'a> { text: &'a str, rx: &'a mut watch::Receiver<i64> }
impl<'a> Holds<'a> { async fn wait(&mut self) -> String { self.rx.changed().await.unwrap(); format!("{} {}", self.text, *self.rx.borrow()) } }
// A receiver that was lent is waited for again and again, and still gives what is sent.
async fn told(rx: &mut oneshot::Receiver<i64>, ms: u64) -> Option<i64> {
    tokio::select! { v = &mut *rx => v.ok(), _ = tokio::time::sleep(Duration::from_millis(ms)) => None }
}
#[tokio::main]
async fn main() {
    let mut v = vec![1]; let mut w = vec![1, 2];
    let (a, b) = tokio::join!(fill(&mut v, 7), fill(&mut w, 8));
    println!("{} {} {:?} {:?}", a, b, v, w);
    let mut n = 0; let mut s = String::from("a");
    let ((), c) = tokio::join!(async { n += 5; s.push_str("bc"); }, async { 3 });
    println!("{} {} {}", n, s, c);
    let one = Loud("one"); let two = Loud("two");
    let r = tokio::join!(look(&one), eat(two));
    println!("{:?}", r);
    println!("after {}", one.0);
    // the sender goes with its arm, so the other one ends
    let (tx, mut rx) = mpsc::channel::<i64>(4);
    let ((), all) = tokio::join!(async move { for i in 0..3 { tx.send(i).await.unwrap(); } }, async { let mut all = vec![]; while let Some(x) = rx.recv().await { all.push(x); } all });
    println!("{:?}", all);
    let (ta, ra) = mpsc::channel(4); let (tb, rb) = mpsc::channel(4);
    let mut t = Two { a: ra, b: rb, seen: vec![] };
    tb.send(5).await.unwrap(); println!("{:?}", t.next().await);
    ta.send(6).await.unwrap(); println!("{:?}", t.next().await);
    drop(ta); drop(tb); println!("{:?} {:?}", t.next().await, t.seen);
    // a handle that is waited for in turns
    let (go, wait) = oneshot::channel::<()>(); let mut go = Some(go);
    let mut h = tokio::spawn(async move { wait.await.unwrap(); 42 });
    let mut ticks = 0;
    let got = loop { tokio::select! { r = &mut h => break r.unwrap(), _ = sleep(Duration::from_millis(10)) => { ticks += 1; if ticks == 2 { go.take().unwrap().send(()).unwrap(); } } } };
    println!("{} {}", got, ticks > 1);
    let (wt, mut wr) = watch::channel(0);
    { let name = String::from("held"); let mut k = Holds { text: &name, rx: &mut wr };
      let (r, _) = tokio::join!(k.wait(), async { wt.send(9).unwrap(); }); println!("{}", r); }
    let (ot, or) = oneshot::channel::<Loud>();
    tokio::select! { r = or => println!("got {}", r.unwrap().0), _ = async { ot.send(Loud("sent")).ok(); sleep(Duration::from_secs(9)).await } => println!("late") }
    let (bt, _) = broadcast::channel::<i64>(4); println!("{}", bt.receiver_count());
    let m = Arc::new(Mutex::new(vec![0])); let k = m.clone();
    tokio::join!(async { m.lock().unwrap().push(1); }, async { k.lock().unwrap().push(1); });
    println!("{:?} {}", m.lock().unwrap(), Arc::strong_count(&k));
    let (tx, mut rx) = oneshot::channel::<i64>();
    let (a, b) = (told(&mut rx, 5).await, told(&mut rx, 5).await);
    tx.send(4).unwrap();
    println!("{:?} {:?} {:?}", a, b, told(&mut rx, 5000).await);
    println!("end");
}
