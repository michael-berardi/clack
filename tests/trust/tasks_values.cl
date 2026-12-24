use std::time;
use std::sync;
use std::task;
struct S { total: i64 }
impl S {
    async fn add(&mut self, n: i64) { self.total += n; }
    async fn go(&self) -> i64 { let h = task::spawn(twice(self.total)); h.await.unwrap() }
}
async fn twice(n: i64) -> i64 { n * 2 }
async fn fail(n: i64) -> Result<i64, String> { if n > 0 { Ok(n) } else { Err(String::from("neg")) } }
async fn chain() -> Result<i64, String> {
    let h: JoinHandle<Result<i64, String>> = task::spawn(async move { let a = fail(1).await?; let b = fail(a).await?; Ok(a + b) });
    h.await?
}
async fn main() {
    let mut s = S { total: 1 };
    s.add(4).await;
    println!("{}", s.go().await);
    println!("{}", chain().await.unwrap());
    let x = task::spawn_blocking(|| fail(3));
    println!("{}", task::join(x).unwrap().unwrap());
    let h = task::spawn(async { let (a, b) = join!(twice(1), twice(2)); a + b });
    println!("{}", h.await.unwrap());
    let r = task::timeout(300000, async { time::sleep_ms(1).await; 9 }).await;
    println!("{}", r.unwrap());
    let h = task::spawn(async move {});
    println!("{}", h.await.is_ok());
    for i in 0..3 {
        let tag = format!("t{}", i);
        let shown = tag.clone();
        task::spawn(async move { shown.len() }).await.unwrap();
        println!("{}", tag);
    }
}
