// Generic functions and types, closures and `dyn` values together with tasks, channels and `async` blocks. What this prints is tasks_closure_values.txt (test_tasks.sh).
use std::task::{self, mpsc};
use std::fmt::{Debug, Display};
use std::thread;
#[derive(Debug, Clone)] enum AppErr { Parse(String), Low(i64) }
impl From<String> for AppErr { fn from(s: String) -> Self { AppErr::Parse(s) } }
struct Wrap<T> { v: T, name: String }
impl<T: Clone + Debug> Wrap<T> {
    async fn show(&self) -> String { let v = self.v.clone(); task::spawn(async move { format!("{:?}", v) }).await.unwrap() }
    fn run<R, F: FnOnce(T) -> R + Send + 'static>(self, f: F) -> task::JoinHandle<R> { task::spawn(async move { f(self.v) }) }
    async fn both(&self) -> (T, String) { join!(async { self.v.clone() }, async { self.name.clone() }) }
}
trait Job { async fn go(&self) -> i64; fn boxed(self) -> Box<dyn Job> where Self: Sized + 'static { Box::new(self) } }
struct A(i64); impl Job for A { async fn go(&self) -> i64 { let n = self.0; task::spawn(async move { n * 3 }).await.unwrap() } }
struct B { s: String } impl Job for B { async fn go(&self) -> i64 { let s = self.s.clone(); std::time::sleep_ms(1).await; s.len() as i64 } }
fn read(s: &str) -> Result<i64, String> { s.parse::<i64>().map_err(|e| format!("no: {}", s)) }
async fn parse(s: String) -> Result<i64, AppErr> { let r: Result<i64, AppErr> = async { let n = read(&s)?; if n < 0 { return Err(AppErr::Low(n)); } Ok(n + 1) }.await; r }
async fn first<T: Clone + Display>(xs: &Vec<T>, ok: fn(&T) -> bool) -> Option<T> { let r = 'f: { for x in xs { if ok(x) { break 'f Some(x.clone()); } } None }; r }
async fn retry<T, F: FnMut(i64) -> Option<T>>(mut f: F) -> T { let mut i = 0; loop { if let Some(x) = f(i) { break x; } i += 1; } }
fn long(s: &String) -> bool { s.len() > 1 }
async fn race<T: Clone + Send>(a: T, b: T) -> T { select! { _ = std::time::sleep_ms(1) => a, _ = std::time::sleep_ms(300000) => b } }
async fn fan<T: Clone + Debug, R: Debug>(xs: Vec<T>, f: fn(T) -> R) -> Vec<R> { let mut hs = Vec::new(); for x in xs { hs.push(thread::spawn(move || f(x))); } hs.into_iter().map(|h| h.join().unwrap()).collect() }
struct Own { v: Vec<i64> } impl Own { fn kept(self) -> Box<dyn Fn(usize) -> i64> { Box::new(move |i| { let (a, _) = join!(async { self.v[i] }, async { 1 }); a }) } }
struct Holds { tx: mpsc::Sender<i64> }
struct Pool<T> { all: Vec<task::JoinHandle<T>> }
impl<T> Pool<T> {
    fn new() -> Self { Pool { all: Vec::new() } }
    fn add<F: FnOnce() -> T + Send + 'static>(&mut self, f: F) { self.all.push(thread::spawn(f)); }
    async fn wait(self) -> Vec<T> { let mut o = vec![]; for h in self.all { if let Ok(x) = h.await { o.push(x); } } o }
}
async fn main() {
    let w = Wrap { v: vec![1, 2], name: "w".to_string() }; println!("{} {:?}", w.show().await, w.both().await); println!("{:?}", w.run(|v| v.len()).await);
    let jobs: Vec<Box<dyn Job>> = vec![A(2).boxed(), B { s: "abc".to_string() }.boxed()]; for j in &jobs { println!("{}", j.go().await); }
    for j in jobs { println!("{:?}", task::spawn(async move { j.go().await }).await); }
    println!("{:?} {:?} {:?}", parse("4".to_string()).await, parse("-4".to_string()).await, parse("x".to_string()).await);
    println!("{:?}", first(&vec!["a".to_string(), "bc".to_string()], long).await);
    let mut seen = 0; let r = retry(|i| { seen += 1; if i > 2 { Some(format!("at {}", i)) } else { None } }).await; println!("{} {}", r, seen);
    println!("{}", race("left".to_string(), "right".to_string()).await);
    let k = 10; println!("{:?}", fan(vec![1i64, 2, 3], |x| x * 10).await); println!("{:?}", fan(vec!["a".to_string(), "b".to_string()], |x| x.to_uppercase()).await);
    let base = vec![1, 2, 3]; let name = "n".to_string();
    let mk: Box<dyn Fn(usize) -> task::JoinHandle<i64>> = Box::new(move |i| { let b = base.clone(); let n = name.len() as i64; task::spawn(async move { b[i] + n }) }); println!("{:?} {:?}", mk(0).await, mk(2).await);
    let (tx, mut rx) = mpsc::unbounded_channel::<Box<dyn Fn(i64) -> i64 + Send>>(); tx.send(Box::new(|x| x + 1)).unwrap(); tx.send(Box::new(move |x| x * k)).unwrap(); drop(tx); while let Some(f) = rx.recv().await { println!("{}", f(5)); }
    let h: task::JoinHandle<Box<dyn Fn(i64) -> i64 + Send>> = task::spawn(async move { let f: Box<dyn Fn(i64) -> i64 + Send> = Box::new(move |x| x - k); f }); println!("{}", h.await.unwrap()(3));
    let res: Vec<Result<i64, AppErr>> = vec![task::spawn(parse("7".to_string())).await.unwrap(), task::spawn(async { let n = read("q")?; Ok::<i64, AppErr>(n) }).await.unwrap()]; println!("{:?}", res);
    // drop, handles from a function in a list, a closure as the result of a task
    let (tx, mut rx) = mpsc::channel::<i64>(4); let one = Holds { tx: tx }; drop(one); println!("{:?}", rx.recv().await);
    let mut p = Pool::new(); for i in 0..3 { p.add(move || format!("{}", i)); } println!("{:?}", p.wait().await);
    let h = task::spawn(async move { let g = move |x: i64| x + k; g }); println!("{}", h.await.unwrap()(1));
    let h = thread::spawn(move || { let v: Vec<i64> = vec![]; v[k as usize] }); println!("{}", h.join().is_err());
    let h = thread::spawn(|| loop { std::time::sleep_ms(1); }); h.abort();
    let (tx, mut rx) = mpsc::unbounded_channel(); let f = move |x: i64| { let _ = tx.send(x * 2); }; thread::spawn(move || { f(1); f(2); }).join().unwrap(); while let Some(x) = rx.recv().await { println!("{}", x); }
    let (a, b) = join!(async { let n = read("q")?; Ok::<i64, AppErr>(n) }, async { let n = read("5")?; if n > 3 { return Err(AppErr::Low(n)); } Ok(n) }); println!("{:?} {:?}", a, b);
    // a task in a closure that is kept takes only what it uses, and an arm of join! lends it
    let base = vec![1, 2, 3]; { let lent: Box<dyn Fn(usize) -> i64> = Box::new(|i| { let (a, b) = join!(async { base[i] }, async { base.len() }); a + b as i64 }); println!("{} {}", lent(0), lent(1)); } println!("{:?}", base);
    let s = "a".to_string(); let once: Box<dyn FnOnce() -> task::JoinHandle<String>> = Box::new(move || task::spawn(async move { s })); println!("{:?}", once().await);
    let (tx, mut rx) = mpsc::unbounded_channel::<i64>(); let f: Box<dyn Fn(i64)> = Box::new(move |i| { select! { _ = std::time::sleep_ms(300000) => {}, _ = async { let _ = tx.send(i * k); } => {} } }); f(1); f(2); drop(f); while let Some(x) = rx.recv().await { println!("{}", x); }
    println!("{}", Own { v: vec![4, 5] }.kept()(1));
}
