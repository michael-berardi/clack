// Generic functions and types, closures and `dyn` values together with tasks, channels and `async` blocks. What this prints is tasks_generic.txt (test_tasks.sh).
use std::task;
use std::task::{mpsc, oneshot, watch, broadcast};
use std::fmt::Debug;
use std::thread;
#[derive(Debug, Clone, PartialEq)]
struct Pair<A, B> { a: A, b: B }
async fn twice<T: Clone>(x: T) -> (T, T) { (x.clone(), x) }
async fn late<T>(x: T, ms: i64) -> T { std::time::sleep_ms(ms).await; x }
fn start<T: Send + 'static>(x: T) -> task::JoinHandle<T> { task::spawn(async move { x }) }
fn begin<T, F: FnOnce() -> T + Send + 'static>(f: F) -> thread::JoinHandle<T> { thread::spawn(f) }
async fn all<T: Clone>(xs: Vec<T>) -> Vec<T> { let mut hs = Vec::new(); for x in xs { hs.push(task::spawn(late(x, 1))); } let mut out = Vec::new(); for h in hs { out.push(h.await.unwrap()); } out }
async fn pump<T: Clone + Debug>(xs: Vec<T>) -> usize {
    let (tx, mut rx) = mpsc::channel::<T>(2);
    task::spawn(async move { for x in xs { if tx.send(x).await.is_err() { break; } } });
    let mut n = 0; while let Some(x) = rx.recv().await { println!("got {:?}", x); n += 1; } n
}
async fn ask<Q, A>(q: Q, f: fn(Q) -> A) -> Result<A, String> { let (tx, rx) = oneshot::channel::<A>(); task::spawn(async move { let _ = tx.send(f(q)); }); rx.await }
struct Hub<T> { tx: mpsc::Sender<T>, sent: usize }
impl<T: Clone> Hub<T> { fn new() -> (Hub<T>, mpsc::Receiver<T>) { let (tx, rx) = mpsc::channel(8); (Hub { tx, sent: 0 }, rx) } async fn send(&mut self, x: T) -> bool { self.sent += 1; self.tx.send(x).await.is_ok() } }
struct Later<T> { h: Option<task::JoinHandle<T>> }
impl<T> Later<T> { fn new(x: T) -> Self { Later { h: Some(task::spawn(async move { x })) } } async fn get(self) -> Result<T, String> { match self.h { Some(h) => h.await, None => Err("none".to_string()) } } }
fn len(s: String) -> usize { s.len() }
async fn main() {
    println!("{:?} {:?}", twice(1).await, twice("a".to_string()).await);
    println!("{:?}", start(Pair { a: 1, b: vec!["x".to_string()] }).await);
    println!("{:?}", begin(|| Pair { a: "l".to_string(), b: 2 }).join().unwrap());
    println!("{:?}", all(vec!["p".to_string(), "q".to_string()]).await);
    println!("{:?}", all(vec![Pair { a: 1, b: 2 }]).await);
    println!("{}", pump(vec![Pair { a: 1, b: 'c' }, Pair { a: 2, b: 'd' }]).await);
    println!("{:?}", ask("four".to_string(), len).await);
    let (mut hub, mut rx) = Hub::new(); hub.send(Pair { a: 1.5, b: true }).await; println!("{:?} {}", rx.recv().await, hub.sent);
    println!("{:?}", Later::new(vec![1, 2]).get().await);
    let (a, b) = join!(late(1, 3), late("z".to_string(), 1)); println!("{} {}", a, b);
    println!("{:?}", task::timeout(5, late(1, 300000)).await); println!("{:?}", task::timeout(300000, late(Pair { a: 1, b: 1 }, 1)).await);
    select! { x = late(3, 1) => println!("sel {}", x), y = late("never".to_string(), 3000) => println!("{}", y) }
    let (w, mut r) = watch::channel(Pair { a: 0, b: 0 }); w.send(Pair { a: 3, b: 4 }).unwrap(); r.changed().await.unwrap(); println!("{:?}", r.borrow());
    let (b1, mut b2) = broadcast::channel::<Pair<i64, i64>>(4); b1.send(Pair { a: 5, b: 6 }).unwrap(); println!("{:?}", b2.recv().await);
    let x: Result<i64, String> = async { let n: i64 = "12".parse().map_err(|_| "bad".to_string())?; if n > 100 { return Err("big".to_string()); } Ok(n) }.await; println!("{:?}", x);
}
