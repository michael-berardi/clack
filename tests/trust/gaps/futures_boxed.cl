use std::future::Future;
use std::pin::Pin;
use std::sync::{Arc, Mutex};
use std::time::Duration;

type Boxed<T> = Pin<Box<dyn Future<Output = T> + Send>>;
struct Client { name: String, calls: Mutex<u32> }
impl Client {
    async fn get(&self, n: u32) -> Result<u32, String> {
        *self.calls.lock().unwrap() += 1;
        println!("get {} {}", self.name, n);
        if n == 0 { Err("zero".to_string()) } else { Ok(n * 2) }
    }
    fn later(self: Arc<Self>, n: u32) -> Boxed<u32> {
        println!("later {}", n);
        Box::pin(async move { println!("later runs"); self.get(n).await.unwrap_or(0) })
    }
    fn plain<'a>(&'a self, n: u32) -> impl Future<Output = u32> + 'a {
        println!("plain {}", n);
        async move { println!("plain runs"); self.get(n).await.unwrap_or(99) }
    }
}
trait Source { fn read(&self, n: u32) -> Boxed<String>; }
struct A; struct B { with: String }
impl Source for A { fn read(&self, n: u32) -> Boxed<String> { Box::pin(async move { format!("a{}", n) }) } }
impl Source for B { fn read(&self, n: u32) -> Boxed<String> { let w = self.with.clone(); Box::pin(async move { println!("b runs"); format!("{}{}", w, n) }) } }

async fn retry<T, F, Fut>(times: u32, mut f: F) -> Result<T, String> where F: FnMut(u32) -> Fut, Fut: Future<Output = Result<T, String>> {
    let mut last = String::new();
    for i in 0..times { match f(i).await { Ok(v) => return Ok(v), Err(e) => last = format!("{} {}", e, i) } }
    Err(last)
}
fn go<F>(future: F) -> tokio::task::JoinHandle<F::Output> where F: Future + Send + 'static, F::Output: Send + 'static {
    println!("go");
    tokio::spawn(async move { future.await })
}
async fn work(c: Arc<Client>, n: u32) -> u32 { println!("work {}", n); c.get(n).await.unwrap() }
fn block<F: Future>(f: F) -> F::Output { tokio::task::block_on(f) }

async fn run() -> Result<(), String> {
    let c = Arc::new(Client { name: "c".to_string(), calls: Mutex::new(0) });
    let l = c.clone().later(4);
    println!("have it");
    println!("{}", l.await);
    let p = c.plain(5);
    println!("have it too");
    println!("{}", p.await);
    let all: Vec<Box<dyn Source>> = vec![Box::new(A), Box::new(B { with: "b".into() })];
    for (i, s) in all.iter().enumerate() { println!("{}", s.read(i as u32).await); }
    let got = retry(3, |i| { let c = c.clone(); async move { c.get(i).await } }).await?;
    println!("got {}", got);
    println!("{:?}", retry(2, |_| c.get(0)).await);
    println!("{:?}", go(work(c.clone(), 7)).await);
    let d = c.clone();
    println!("{:?}", go(async move { println!("in"); d.get(8).await }).await);
    let mut kept: Vec<Boxed<u32>> = Vec::new();
    for i in 1..3u32 { let c = c.clone(); kept.push(Box::pin(async move { c.get(i).await.unwrap() })); }
    println!("{} kept", kept.len());
    for k in kept { println!("{}", k.await); }
    println!("{}", c.calls.lock().unwrap());
    Ok(())
}
fn main() {
    println!("{:?}", block(run()));
    let n = 3;
    let text = String::from("xyz");
    println!("{}", block(async { println!("{}", text); text.len() + n }));
    println!("{}", text);
    let mut sum = 0;
    block(async { for i in 0..4 { sum += i; } });
    println!("{}", sum);
}
