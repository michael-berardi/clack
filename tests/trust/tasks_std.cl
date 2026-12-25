use std::collections::HashMap;
use std::sync::Arc;
use std::time::{Duration, Instant};
use tokio::process::Command;
use tokio::sync::{mpsc, Mutex};
use tokio::time::{sleep, timeout};

static LOG: Mutex<Vec<String>> = Mutex::const_new(Vec::new());

async fn add(m: Arc<Mutex<HashMap<String, i64>>>, k: &str, n: i64) {
    let mut g = m.lock().await;
    let was = g.get(k).copied().unwrap_or(0);
    sleep(Duration::from_millis(5)).await;
    g.insert(k.to_string(), was + n);
}
#[tokio::main]
async fn main() {
    let m = Arc::new(Mutex::new(HashMap::new()));
    let mut hs = Vec::new();
    for i in 0..10 { let m = m.clone(); hs.push(tokio::spawn(async move { add(m, "a", i).await; })); }
    for h in hs { h.await.unwrap(); }
    println!("{:?}", m.lock().await.get("a"));

    let t = Instant::now();
    let r = timeout(Duration::from_millis(100), Command::new("sleep").arg("5").kill_on_drop(true).output()).await;
    println!("{} {}", r.is_err(), t.elapsed() < Duration::from_secs(2));
    let r = tokio::time::timeout(Duration::from_secs(5), Command::new("echo").arg("hi").output()).await;
    match r { Ok(Ok(o)) => println!("{:?}", String::from_utf8_lossy(&o.stdout)), Ok(Err(e)) => println!("{}", e), Err(e) => println!("late {}", e) }

    let g = m.lock().await;
    println!("{}", timeout(Duration::from_millis(50), m.lock()).await.is_err());
    drop(g);
    println!("{}", timeout(Duration::from_millis(50), m.lock()).await.is_ok());

    let std_lock = Arc::new(std::sync::Mutex::new(1));
    let l = std_lock.clone();
    let h = tokio::spawn(async move { let _g = l.lock().unwrap(); panic!("oh"); });
    println!("{}", h.await.is_err());
    println!("{}", std_lock.is_poisoned());
    println!("{}", *std_lock.lock().unwrap_or_else(|e| e.into_inner()));
    let held = m.clone();
    let h = tokio::spawn(async move { let _g = held.lock().await; sleep(Duration::from_secs(10)).await; });
    sleep(Duration::from_millis(30)).await;
    h.abort();
    println!("{}", timeout(Duration::from_secs(1), m.lock()).await.is_ok());

    let (tx, mut rx) = mpsc::channel(4);
    tokio::spawn(async move { for i in 0..3 { tx.send(i).await.unwrap(); } });
    while let Some(x) = rx.recv().await { LOG.lock().await.push(format!("{}", x)); }
    println!("{:?}", LOG.lock().await);
}
