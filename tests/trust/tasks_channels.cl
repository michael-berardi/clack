// Channels of values and semaphores of std::task. What this prints is tasks_channels.txt (test_tasks.sh).
use std::task;
use std::task::mpsc;
use std::task::{oneshot, broadcast, watch, Semaphore};
use std::time;

#[derive(Debug, Clone)]
enum Command { Add(i64), Say { text: String }, Ask(String, oneshot::Sender<i64>), Stop }
struct Hub { out: mpsc::Sender<String>, news: broadcast::Sender<String>, all: Vec<mpsc::UnboundedSender<i64>> }

static GATE: Semaphore = Semaphore::const_new(2);

async fn count(mut rx: mpsc::Receiver<Command>) -> i64 {
    let mut n = 0;
    while let Some(c) = rx.recv().await {
        match c {
            Command::Add(k) => { n += k; }
            Command::Say { text } => println!("said {}", text),
            Command::Ask(what, back) => { let _ = back.send(n + what.len() as i64); }
            Command::Stop => { break; }
        }
    }
    n
}
async fn worker(hub: Hub, id: i64) {
    let _ = hub.out.send(format!("worker {}", id)).await;
    for one in &hub.all { let _ = one.send(id * 10); }
}
async fn gated(done: mpsc::UnboundedSender<bool>) {
    let permit = GATE.acquire().await.unwrap();
    let few = GATE.available_permits() < 2;
    time::sleep_ms(5).await;
    let _ = done.send(few);
    drop(permit);
}
async fn main() {
    let (tx, rx) = mpsc::channel(4);
    let all = task::spawn(count(rx));
    for i in 0..10 { tx.send(Command::Add(i)).await.unwrap(); }
    tx.send(Command::Say { text: "hi".to_string() }).await.unwrap();
    let (back, answer) = oneshot::channel::<i64>();
    tx.send(Command::Ask("four".to_string(), back)).await.unwrap();
    println!("asked: {:?}", answer.await);
    tx.send(Command::Stop).await.unwrap();
    println!("counted {}", all.await.unwrap());
    println!("after the receiver: {:?} closed={}", tx.send(Command::Stop).await, tx.is_closed());

    // the last sender that goes ends the loop
    let (tx, mut rx) = mpsc::unbounded_channel::<String>();
    for i in 0..3 { let tx = tx.clone(); task::spawn(async move { tx.send(format!("part {}", i)).unwrap(); }); }
    drop(tx);
    let mut parts = Vec::new();
    while let Some(p) = rx.recv().await { parts.push(p); }
    parts.sort();
    println!("{:?}", parts);

    // full and empty
    let (tx, mut rx) = mpsc::channel::<i64>(1);
    println!("{:?} {:?} {:?}", rx.try_recv(), tx.try_send(1), tx.try_send(2));
    println!("full: {:?}", task::timeout(20, tx.send(3)).await);
    println!("{:?} {:?}", rx.recv().await, rx.try_recv());
    rx.close();
    println!("{:?} {:?}", tx.try_send(4), rx.recv().await);

    // what a panic held is released
    let (tx, mut rx) = mpsc::channel::<i64>(1);
    let h = task::spawn(async move { tx.send(7).await.unwrap(); let v: Vec<i64> = Vec::new(); v[3] });
    println!("{:?} {:?} {}", rx.recv().await, rx.recv().await, h.await.is_err());
    let (back, answer) = oneshot::channel::<String>();
    drop(back);
    println!("{:?}", answer.await);
    let (back, answer) = oneshot::channel::<String>();
    drop(answer);
    println!("{:?}", back.send("nobody".to_string()));

    // broadcast: each receiver gets all, a slow one is told what it missed
    let (news, mut a) = broadcast::channel::<String>(2);
    let mut b = news.subscribe();
    println!("{:?}", news.send("one".to_string()));
    println!("{:?}", a.recv().await);
    for w in vec!["two".to_string(), "three".to_string()] { news.send(w).unwrap(); }
    println!("{:?} {:?} {:?}", b.recv().await, b.recv().await, b.recv().await);
    println!("{:?}", b.try_recv());
    let mut seen = 0;
    for _ in 0..2 { select! { m = a.recv() => { seen += m.unwrap().len(); } _ = time::sleep_ms(300000) => { println!("late"); } } }
    println!("select read on: {}", seen);
    drop(news);
    println!("{:?}", a.recv().await);

    // watch
    let (state, mut now) = watch::channel("idle".to_string());
    let follow = task::spawn(async move {
        let mut last = now.borrow();
        while now.changed().await.is_ok() { last = now.borrow_and_update(); if last == "done" { break; } }
        last
    });
    for s in vec!["busy".to_string(), "done".to_string()] { let _ = state.send(s); time::sleep_ms(2).await; }
    println!("{:?} now {}", follow.await, state.borrow());

    // structs with senders in them
    let (out, mut lines) = mpsc::channel::<String>(8);
    let (news, _keep) = broadcast::channel::<String>(1);
    let (n1, mut r1) = mpsc::unbounded_channel::<i64>();
    let (n2, mut r2) = mpsc::unbounded_channel::<i64>();
    let hub = Hub { out: out, news: news, all: vec![n1, n2] };
    let h = task::spawn(worker(hub, 4));
    println!("{:?} {:?} {:?}", lines.recv().await, r1.recv().await, r2.recv().await);
    h.await.unwrap();
    println!("{:?} {:?}", lines.recv().await, r1.recv().await);

    // semaphores
    let (done, mut ends) = mpsc::unbounded_channel();
    for _ in 0..6 { task::spawn(gated(done.clone())); }
    drop(done);
    let mut few = 0;
    while let Some(f) = ends.recv().await { if f { few += 1; } }
    println!("{} of 6 behind the gate, {} free", few, GATE.available_permits());
    let s = Semaphore::new(1);
    let one = s.acquire().await.unwrap();
    println!("{} {}", s.try_acquire().is_err(), task::timeout(10, s.acquire()).await.is_err());
    s.close();
    println!("{:?}", s.acquire().await.is_err());
    drop(one);
}
