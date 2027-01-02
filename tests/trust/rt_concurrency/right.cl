// What the fast paths of the runtime must not change: channels, waiting with a limit, joined texts, letters, atomics, hashes.
use std::sync;
use std::task::{mpsc, oneshot, broadcast, watch};
use std::time;
use std::crypto::sha256;

fn since(start: i64) -> i64 { (time::monotonic_ns() - start) / 1000000 }
fn sender(c: i64) -> i64 { time::sleep_ms(50); sync::channel_send(c, "late"); 0 }
fn closer(c: i64) -> i64 { time::sleep_ms(50); sync::channel_close(c); 0 }
fn adder(a: i64) -> i64 { for i in 0..20000 { sync::atomic_fetch_add(a, 1, if i % 2 == 0 { 0 } else { 4 }); } 0 }

fn with_limit() {
    let c = sync::channel_new();
    let t = time::monotonic_ns();
    println!("none {:?} {}", sync::channel_recv_timeout(c, 60), since(t) >= 59 && since(t) < 20000);
    let t = time::monotonic_ns();
    println!("at once {:?} {:?} {}", sync::channel_recv_timeout(c, 0), sync::channel_recv_timeout(c, -5), since(t) < 5000);
    sync::channel_send(c, "a"); sync::channel_send(c, "");
    println!("there {:?} {:?}", sync::channel_recv_timeout(c, 0), sync::channel_recv_timeout(c, 9223372036854775807));
    let t = time::monotonic_ns(); let h = std::thread::spawn(sender, c);
    println!("woken {:?} {}", sync::channel_recv_timeout(c, 60000), since(t) < 30000); std::thread::join(h);
    let t = time::monotonic_ns(); let h = std::thread::spawn(closer, c);
    println!("closed while it waits {:?} {}", sync::channel_recv_timeout(c, 60000), since(t) < 30000); std::thread::join(h);
    println!("closed {:?}", sync::channel_recv_timeout(c, 60000));
    sync::channel_drop(c);
    println!("dropped {:?}", sync::channel_recv_timeout(c, 60000));
}

async fn waits(c: i64) -> i64 { let _ = sync::channel_recv_timeout(c, 600000).await; println!("never"); 1 }
async fn in_tasks() {
    let c = sync::channel_new();
    let h = task::spawn(waits(c)); time::sleep_ms(30).await; let t = time::monotonic_ns();
    h.abort(); println!("aborted {} {}", h.await.is_err(), since(t) < 30000);
    let t = time::monotonic_ns();
    println!("cut {} {}", task::timeout(40, waits(c)).await.is_err(), since(t) < 30000);
    sync::channel_drop(c);
}

// A ring that wraps, in every state, with a small room and without a limit.
async fn rings() {
    for room in [1, 2, 3, 4, 5, 7, 8, 9, 64] {
        let (tx, mut rx) = mpsc::channel::<String>(room); let (mut put, mut got) = (0i64, 0i64);
        for step in 1..200 {
            for _ in 0..step % 11 { if tx.try_send(put.to_string()).is_ok() { put += 1; } }
            for _ in 0..step % 7 { match rx.try_recv() { Ok(s) => { assert!(s == got.to_string()); got += 1; } Err(_) => {} } }
            assert!(put - got <= room as i64);
        }
        while got < put { assert!(rx.recv().await == Some(got.to_string())); got += 1; }
        drop(tx); assert!(rx.recv().await.is_none());
    }
    let (tx, mut rx) = mpsc::channel::<i64>(3); let mut all = vec![];
    for p in 0..4 { let tx = tx.clone(); all.push(task::spawn(async move { for i in 0..5000 { tx.send(p * 5000 + i).await.unwrap(); } })); }
    drop(tx); let (mut n, mut sum) = (0, 0); let mut last = [-1, -1, -1, -1];
    while let Some(x) = rx.recv().await { n += 1; sum += x; let p = (x / 5000) as usize; assert!(last[p] < x); last[p] = x; }
    for h in all { h.await.unwrap(); }
    println!("bounded {} {}", n, sum);
    let (tx, mut rx) = broadcast::channel::<i64>(5); for i in 0..20 { tx.send(i).unwrap(); }
    println!("broadcast {:?} {:?}", rx.recv().await, rx.recv().await);
    let (tx, mut rx) = watch::channel::<i64>(1); for i in 2..9 { tx.send(i).unwrap(); } rx.changed().await.unwrap(); println!("watch {}", *rx.borrow());
    let (tx, rx) = oneshot::channel::<String>(); tx.send("one".to_string()).unwrap(); println!("oneshot {:?}", rx.await);
}

fn slow_case(s: &[u8], first: u8) -> Vec<u8> { let mut v = vec![]; for b in s { v.push(if *b >= first && *b < first + 26 { *b ^ 32 } else { *b }); } v }
fn letters() {
    let mut all = String::new(); for i in 1..128u8 { all.push(i as char); } all.push_str("ÄÖÜäöüÀß€🙂AZaz@[`{"); let all = all.repeat(2);
    let mut n = 0;
    for from in 0..130 { for len in 0..140 {
        if !all.is_char_boundary(from) || !all.is_char_boundary(from + len) { continue; }
        let s = &all[from..from + len]; n += 1;
        assert!(s.to_lower().as_bytes() == &slow_case(s.as_bytes(), b'A')[..]); assert!(s.to_upper().as_bytes() == &slow_case(s.as_bytes(), b'a')[..]);
    } }
    println!("letters {}", n > 15000);
}
fn joined() {
    let none: Vec<String> = vec![]; println!("[{}]", none.join(",")); println!("[{}] [{}]", vec![String::new()].join(","), vec![String::new(), String::new()].join(""));
    for sep in ["", ",", ", ", "–", " a separator of more than sixteen bytes "] { for n in [1, 2, 3, 50] {
        let v: Vec<String> = (0..n).map(|i| "x".repeat(i % 40)).collect(); let mut want = String::new();
        for (i, s) in v.iter().enumerate() { if i > 0 { want.push_str(sep); } want.push_str(s); }
        let mut got = v.join(sep); assert!(got == want); got.push_str("!"); assert!(got.len() == want.len() + 1);
    } }
    println!("joined");
}
fn atomics() {
    let a = sync::atomic_new(5); let hs: Vec<i64> = (0..4).map(|_| std::thread::spawn(adder, a)).collect(); for h in hs { std::thread::join(h); }
    println!("atomic {} {} {}", sync::atomic_load(a, 1), sync::atomic_cas(a, 80005, 7, 3), sync::atomic_cas(a, 80005, 8, 4));
    sync::atomic_store(a, -3, 2); println!("{}", sync::atomic_fetch_add(a, 1, 0)); sync::atomic_drop(a);
    println!("dropped {} {} {}", sync::atomic_load(a, 4), sync::atomic_fetch_add(a, 1, 4), sync::atomic_cas(a, 0, 1, 4));
    let c = sync::channel_new(); println!("another kind {}", sync::atomic_load(c, 4)); sync::channel_drop(c);
}
async fn main() {
    with_limit(); in_tasks().await; rings().await; letters(); joined(); atomics();
    let mut s = String::new(); for i in 0..300 { println!("sha {}", sha256::str(&s)); s.push((33 + i % 90) as u8 as char); }
}
