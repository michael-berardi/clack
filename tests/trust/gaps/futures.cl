use std::future::Future;

struct Wire { status: u16, bytes: Vec<u8> }

async fn look(url: String) -> Result<Vec<i32>, String> {
    println!("look {}", url);
    if url.is_empty() { return Err("nothing".to_string()); }
    Ok(vec![1, 2, url.len() as i32])
}
async fn transport(name: String, at: Vec<i32>) -> Result<Wire, String> {
    println!("transport {} {:?}", name, at);
    Ok(Wire { status: 200, bytes: name.into_bytes() })
}
async fn fetch_with<R, RF, T, TF>(name: &str, resolver: R, transport: T) -> Result<usize, String>
where
    R: FnOnce(String) -> RF,
    RF: Future<Output = Result<Vec<i32>, String>>,
    T: FnOnce(String, Vec<i32>) -> TF,
    TF: std::future::Future<Output = Result<Wire, String>>,
{
    let at = resolver(name.to_string()).await?;
    let wire = transport(name.to_string(), at).await?;
    if wire.status != 200 { return Err("status".into()); }
    Ok(wire.bytes.len())
}
/// It does not run before it is waited for.
async fn late<F: Future<Output = i32>>(f: F) -> i32 {
    println!("before");
    let got = f.await;
    println!("after");
    got
}
async fn number(n: i32) -> i32 { println!("number {}", n); n * 2 }
fn cleanup(work: impl Future<Output = Result<(), String>> + Send + 'static, mut report: impl FnMut(&str)) {
    report("start");
    match tokio::task::block_on(work) { Ok(()) => report("fine"), Err(e) => report(&format!("bad: {e}")) }
}
async fn twice<Fut, F>(f: F) -> i32 where F: Fn(i32) -> Fut, Fut: Future<Output = i32> {
    let a = f(1);
    println!("made");
    let b = f(2).await;
    a.await + b
}
fn dropped<F: Future<Output = i32>>(f: F) { println!("dropped"); drop(f); }
async fn run() {
    println!("{:?}", fetch_with("abc", |url| async move { look(url).await }, transport).await);
    println!("{:?}", fetch_with("", look, transport).await);
    println!("{:?}", fetch_with("xy", |_| async { Err("no".to_string()) }, |n, at| async move { transport(n, at).await }).await);
    println!("{}", late(async { println!("in"); 7 }).await);
    println!("{}", late(number(4)).await);
    let k = 5;
    println!("{}", late(async { println!("in {}", k); k + 1 }).await);
    println!("{}", twice(|n| async move { println!("n {}", n); n * 10 }).await);
    println!("{}", twice(number).await);
    dropped(number(9));
    dropped(async { println!("never"); 1 });
}
fn main() {
    tokio::task::block_on(run());
    cleanup(async { println!("cleaning"); Ok(()) }, |s| println!("[{}]", s));
    let mut seen = Vec::new();
    cleanup(async { Err("stuck".to_string()) }, |s| seen.push(s.to_string()));
    println!("{:?}", seen);
}
