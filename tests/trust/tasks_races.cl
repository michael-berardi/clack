// Tasks that are aborted, that finish, panic and take from channels all at once: nothing is lost or taken twice, and nothing waits for
// ever. What this prints is tasks_races.txt (test_tasks.sh), also with the thread checker.
use std::task;
use std::task::{mpsc, oneshot, broadcast, Semaphore};
use std::sync;
use std::time;

async fn take(mut rx: mpsc::Receiver<String>, out: mpsc::UnboundedSender<String>) {
    while let Some(m) = rx.recv().await { let _ = out.send(m); }
}
async fn either(mut a: mpsc::Receiver<i64>, mut b: mpsc::Receiver<i64>) -> i64 {
    let mut sum = 0; let mut open = 2;
    while open > 0 {
        select! {
            m = a.recv() => { match m { Some(n) => { sum += n; } None => { open -= 1; if open > 0 { while let Some(n) = b.recv().await { sum += n; } open = 0; } } } }
            m = b.recv() => { match m { Some(n) => { sum += n; } None => { open -= 1; if open > 0 { while let Some(n) = a.recv().await { sum += n; } open = 0; } } } }
        }
    }
    sum
}
async fn fill(tx: mpsc::Sender<i64>, from: i64, n: i64) { for i in 0..n { let _ = tx.send(from + i).await; } }
async fn locked(m: i64, i: i64) { sync::mutex_lock(m); if i % 3 == 0 { panic!("while it is locked"); } time::sleep_ms(1).await; sync::mutex_unlock(m); }
async fn guarded(s: Semaphore, i: i64) { let _p = s.acquire().await; if i % 4 == 1 { panic!("with a permit"); } time::sleep_ms(1).await; }
async fn quick(i: i64) -> String { if i % 2 == 0 { time::sleep_ms(i % 4).await; } format!("r{}", i) }

async fn main() {
    // abort against finish against join: always one of the two answers
    let mut fine = 0;
    for i in 0..300 {
        let h = task::spawn(quick(i));
        if i % 3 == 0 { task::spawn(async { 1 }); }
        if i % 5 == 0 { time::sleep_ms(1).await; }
        h.abort();
        match h.await { Ok(s) => { if s == format!("r{}", i) { fine += 1; } } Err(e) => { if e == "task was cancelled" { fine += 1; } } }
    }
    println!("abort or finish: {}", fine);

    // two channels, one select!: every message once
    let mut good = 0;
    for _ in 0..10 {
        let (t1, r1) = mpsc::channel::<i64>(2); let (t2, r2) = mpsc::channel::<i64>(3);
        let all = task::spawn(either(r1, r2));
        task::spawn(fill(t1, 0, 40)); task::spawn(fill(t2, 1000, 40));
        if all.await.unwrap() == 780 + 40780 { good += 1; }
    }
    println!("select! took each once: {}", good);

    // a receiver under a time limit loses nothing when the limit wins
    let (tx, mut rx) = mpsc::channel::<i64>(1);
    task::spawn(async move { for i in 0..50 { if tx.send(i).await.is_err() { break; } if i % 5 == 0 { time::sleep_ms(2).await; } } });
    let mut next = 0; let mut ended = false;
    while !ended {
        match task::timeout(1, rx.recv()).await { Ok(m) => { match m { Some(n) => { if n == next { next += 1; } } None => { ended = true; } } } Err(_) => {} }
    }
    println!("in order under time limits: {}", next);

    // receivers that are stopped while messages arrive
    let (tx, mut left) = mpsc::channel::<String>(100);
    let (out, mut got) = mpsc::unbounded_channel::<String>();
    let mut n = 0;
    for round in 0..20 {
        let (t, r) = mpsc::channel::<String>(4);
        let h = task::spawn(take(r, out.clone()));
        for i in 0..10 { if t.send(format!("{}-{}", round, i)).await.is_ok() { n += 1; } if i == 7 { h.abort(); } }
        let _ = h.await;
    }
    drop(out); drop(tx);
    let mut seen = 0; while let Some(_) = got.recv().await { seen += 1; }
    println!("never more than was sent: {} {}", seen <= n, left.recv().await.is_none());

    // panics with locks and permits
    let m = sync::mutex_new(); let s = Semaphore::new(2); let mut all: Vec<JoinHandle<()>> = Vec::new();
    for i in 0..30 { all.push(task::spawn(locked(m, i))); all.push(task::spawn(guarded(s.clone(), i))); }
    let mut panicked = 0;
    for h in all { if h.await.is_err() { panicked += 1; } }
    sync::mutex_lock(m); sync::mutex_unlock(m);
    println!("panicked {}, permits {}", panicked, s.available_permits());

    // a panic in an arm goes on in the caller, and the other arm is over by then
    let h = task::spawn(async { select! { _ = async { let v: Vec<i64> = Vec::new(); v[1] } => 1, _ = time::sleep_ms(500000) => 2 } });
    println!("{:?}", h.await);
    // time limits in select! in time limits
    let start = time::monotonic_ns();
    let r = task::timeout(30, async {
        select! { r = task::timeout(500000, time::sleep_ms(500000)) => r.is_ok(), _ = async { let _ = join!(time::sleep_ms(400000), time::sleep_ms(300000)); } => true }
    }).await;
    println!("{:?} {}", r.is_err(), (time::monotonic_ns() - start) / 1000000 < 60000);
    // answers that nobody waits for
    let mut nobody = 0;
    for i in 0..100 { let (t, r) = oneshot::channel::<i64>(); if i % 2 == 0 { drop(r); if t.send(i).is_err() { nobody += 1; } } else { let h = task::spawn(async move { t.send(i).is_ok() }); if r.await == Ok(i) { nobody += 1; } let _ = h.await; } }
    println!("answers: {}", nobody);
    let (news, mut last) = broadcast::channel::<i64>(64);
    let mut readers: Vec<JoinHandle<i64>> = Vec::new();
    for _ in 0..8 { let mut r = news.subscribe(); readers.push(task::spawn(async move { let mut sum = 0; while let Ok(n) = r.recv().await { sum += n; } sum })); }
    for i in 0..60 { news.send(i).unwrap(); }
    drop(news);
    let mut same = 0; for h in readers { if h.await.unwrap() == 1770 { same += 1; } }
    println!("all heard all: {} {}", same, last.recv().await.is_ok());
    // an arm that has taken something waits for a mutex of another arm, which waits for its turn; the handles are used more than once
    let m = sync::mutex_new(); let c = sync::channel_new(); let d = sync::channel_new();
    task::spawn(async move { time::sleep_ms(5).await; sync::channel_send(c, "x"); time::sleep_ms(10).await; sync::channel_send(d, "y"); });
    let first = select! {
        n = async { time::sleep_ms(1).await; let _ = sync::channel_recv(c).await; sync::mutex_lock(m); sync::mutex_unlock(m); 1 } => n,
        n = async { sync::mutex_lock(m); let _ = sync::channel_recv(d).await; sync::mutex_unlock(m); time::sleep_ms(300000).await; 2 } => n,
    };
    println!("a mutex between arms: {}", first);
}
