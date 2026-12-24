use std::future::Future;
use std::pin::Pin;
use std::sync::Arc;
async fn say(n: i32) -> i32 { println!("say {}", n); n * 10 }
async fn fails(n: i32) -> Result<i32, String> { println!("fails {}", n); if n > 1 { Err(format!("no {}", n)) } else { Ok(n) } }
struct Hub { name: String }
impl Hub {
    async fn hello(&self, to: &str) -> String { println!("hello runs"); format!("{} to {}", self.name, to) }
    async fn eat(self) -> usize { println!("eat runs"); self.name.len() }
    async fn grow(&mut self, by: &str) -> usize { self.name.push_str(by); self.name.len() }
}
async fn pass<F: Future>(f: F) -> F::Output { println!("pass"); f.await }
async fn both<A: Future<Output = i32>, B: Future<Output = i32>>(a: A, b: B) -> i32 { let y = b.await; let x = a.await; x - y }
fn pick(n: i32) -> Pin<Box<dyn Future<Output = i32> + Send>> { if n > 0 { Box::pin(say(n)) } else { Box::pin(async { println!("none"); 0 }) } }
fn chosen(n: i32) -> impl Future<Output = Result<i32, String>> { println!("chosen"); fails(n) }
type Job = Box<dyn Fn(i32) -> Pin<Box<dyn Future<Output = String> + Send>> + Send + Sync>;
fn job(prefix: &str) -> Job { let p = Arc::new(prefix.to_string()); Box::new(move |n| { let p = p.clone(); Box::pin(async move { println!("job runs"); format!("{}{}", p, n) }) }) }
async fn steps() -> Result<i32, String> {
    let a = pass(fails(0)).await?;
    println!("a {}", a);
    let b = pass(async { let x = fails(1).await?; Ok::<i32, String>(x + 1) }).await?;
    println!("b {}", b);
    let c = pass(fails(b)).await?;
    Ok(c)
}
async fn run() {
    println!("{}", both(say(1), say(2)).await);
    let mut hub = Hub { name: "hub".into() };
    println!("{}", pass(hub.hello("you")).await);
    println!("{}", pass(hub.grow("+")).await);
    println!("{}", pass(hub.hello(&format!("{}!", 5))).await);
    println!("{}", pass(hub.eat()).await);
    println!("{} {}", pick(3).await, pick(0).await);
    println!("{:?}", chosen(2).await);
    let c = chosen(1); println!("made"); println!("{:?}", c.await);
    let j = job("p"); let f = j(4); println!("have f"); println!("{}", f.await);
    println!("{:?}", steps().await);
    let mut n = 0;
    pass(async { n += 5; }).await;
    println!("{}", n);
    let words = vec!["a".to_string(), "b".to_string()];
    let count = pass(async { words.iter().map(|w| w.len()).sum::<usize>() }).await;
    println!("{} {:?}", count, words);
    let mut jobs: Vec<Pin<Box<dyn Future<Output = i32>>>> = vec![Box::pin(say(7)), pick(8)];
    jobs.push(Box::pin(async { 9 }));
    while let Some(f) = jobs.pop() { println!("{}", f.await); }
    let left = say(100); drop(left);
    let late = async { println!("late"); 1 };
    println!("before late");
    println!("{}", late.await);
    let x = say(5);
    println!("before x");
    println!("{}", x.await);
}
fn main() { tokio::task::block_on(run()); }
