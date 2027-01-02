// Nanoseconds for one operation, the best of seven rounds: test_rt_concurrency_perf.sh builds it with two compilers. Names of 0.10.13 only.
use std::sync;
use std::task::mpsc;
use std::time::Instant;
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::atomic::{AtomicI32, AtomicU64, Ordering};
use std::crypto::sha256;
fn said(name: &str, n: i64, mut f: impl FnMut() -> i64) {
    let mut best = i64::MAX; let mut sum = 0i64;
    for _ in 0..7 { let t = Instant::now(); sum = sum.wrapping_add(f()); let ps = t.elapsed().as_nanos() as i64 * 1000 / n; if ps < best { best = ps; } }
    println!("{} {} {}", name, best, sum);
}
fn adder(a: i64) -> i64 { for _ in 0..100000 { sync::atomic_fetch_add(a, 1, 0); } 0 }
fn pusher(c: i64) -> i64 { for _ in 0..50000 { sync::channel_send(c, "message"); } 0 }
async fn main() {
    if std::env::args().len() > 1 {
        let t = Instant::now(); let (mut n, mut all) = (0, 0); while let Some(s) = std::io::read_line() { n += 1; all += s.len(); }
        println!("read_line {} {}", t.elapsed().as_nanos() as i64 * 1000 / n, all); return;
    }
    let (tx, mut rx) = mpsc::channel::<i64>(64);
    said("mpsc_send_recv", 400000, || { let mut s = 0; for i in 0..400000i64 { let _ = tx.try_send(i); if let Ok(x) = rx.try_recv() { s += x; } } s });
    let mut best = i64::MAX;
    for _ in 0..7 { let t = Instant::now(); for i in 0..200000i64 { tx.send(i).await.unwrap(); rx.recv().await; } let ps = t.elapsed().as_nanos() as i64 / 200; if ps < best { best = ps; } } println!("mpsc_await {} 0", best);
    let mut best = i64::MAX;
    for _ in 0..7 { let (tx, mut rx) = mpsc::channel::<i64>(1024); let t = Instant::now(); let h = task::spawn(async move { for i in 0..200000i64 { tx.send(i).await.unwrap(); } });
        let mut s = 0; while let Some(x) = rx.recv().await { s += x; } h.await.unwrap(); let ps = t.elapsed().as_nanos() as i64 / 200; if ps < best { best = ps; } } println!("mpsc_two_threads {} 0", best);
    let c = sync::channel_new();
    said("channel_send_recv", 200000, || { let mut s = 0; for _ in 0..200000 { sync::channel_send(c, "message"); if let Some(m) = sync::channel_recv(c) { s += m.len() as i64; } } s });
    said("channel_two_threads", 50000, || { let h = std::thread::spawn(pusher, c); let mut s = 0; for _ in 0..50000 { if let Some(m) = sync::channel_recv(c) { s += m.len() as i64; } } std::thread::join(h); s });
    for len in [3, 30, 3000] {
        let v: Vec<String> = (0..1000).map(|i| "x".repeat(len)).collect();
        said(&format!("join_1000x{}", len), 100, || { let mut s = 0; for _ in 0..100 { s += v.join(", ").len() as i64; } s });
    }
    for len in [8, 64, 4096] {
        let t = "aB-Z0xYq".repeat(len / 8);
        said(&format!("to_lower_{}", len), 20000, || { let mut s = 0; for _ in 0..20000 { s += t.to_lower().len() as i64; } s });
        said(&format!("to_upper_{}", len), 20000, || { let mut s = 0; for _ in 0..20000 { s += t.to_upper().len() as i64; } s });
    }
    let a = sync::atomic_new(0);
    said("sync_atomic_add", 1000000, || { for _ in 0..1000000 { sync::atomic_fetch_add(a, 1, 0); } 0 });
    said("sync_atomic_load", 1000000, || { let mut s = 0; for _ in 0..1000000 { s += sync::atomic_load(a, 0) & 1; } s });
    said("sync_atomic_4_threads", 400000, || { let hs: Vec<i64> = (0..4).map(|_| std::thread::spawn(adder, a)).collect(); for h in hs { std::thread::join(h); } 0 });
    let n = AtomicU64::new(0); let m = AtomicI32::new(0);
    said("AtomicU64_add", 2000000, || { for _ in 0..2000000 { n.fetch_add(1, Ordering::SeqCst); } 0 });
    said("AtomicI32_add", 2000000, || { for _ in 0..2000000 { m.fetch_add(1, Ordering::SeqCst); } 0 });
    let t = "x".repeat(65536); said("sha256_64K", 200, || { let mut s = 0; for _ in 0..200 { s += sha256::str(&t).len() as i64; } s });
    said("catch_unwind", 2000, || { let mut s = 0; for i in 0..2000i64 { s += catch_unwind(AssertUnwindSafe(|| i)).unwrap(); } s });
}
