// tokio's names in the other ways they are written.
use std::sync::Arc;
use tokio::{sync::{oneshot, RwLock}, task, time::{self, Duration}};

struct Shared { rows: RwLock<Vec<i64>>, gate: tokio::sync::Semaphore }

async fn answer(back: oneshot::Sender<i64>) { time::sleep(Duration::from_millis(5)).await; let _ = back.send(42); }

fn main() {
    let s = Arc::new(Shared { rows: RwLock::new(vec![1, 2]), gate: tokio::sync::Semaphore::new(1) });
    tauri::async_runtime::block_on(async {
        let (tx, rx) = oneshot::channel();
        task::spawn(answer(tx));
        println!("{:?}", time::timeout(Duration::from_secs(2), rx).await);
        let a = s.rows.read().await;
        let b = s.rows.read().await;
        println!("{} {}", a.len(), b[1]);
        println!("{:?}", time::timeout(Duration::from_millis(20), s.rows.write()).await.is_err());
        drop(a); drop(b);
        s.rows.write().await.push(3);
        println!("{:?}", s.rows.read().await);
        let _p = s.gate.acquire().await.unwrap();
        println!("{}", s.gate.available_permits());
    });
    let h = tauri::async_runtime::spawn_blocking(move || 7);
    println!("{:?}", tauri::async_runtime::block_on(h));
    let mut every = 0;
    let r = tokio::select! { _ = time::sleep(Duration::from_millis(10)) => { every += 1; "slept" } _ = time::sleep(Duration::from_secs(5)) => "late" };
    println!("{} {}", r, every);
}
