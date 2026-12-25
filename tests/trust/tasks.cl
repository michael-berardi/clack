// Tasks, .await, timeout, join!, select! and abort. What this prints is tasks.txt (test_tasks.sh).
use std::time;
use std::sync;
use std::fs;
use std::process;
use std::net;
use std::task;

struct Job { name: String, parts: Vec<String> }
struct Worker { label: String, handle: Option<JoinHandle<()>> }

impl Job {
    async fn describe(&self) -> String { time::sleep_ms(1).await; format!("{}:{}", self.name, self.parts.len()) }
}

async fn late_write(path: String) { time::sleep_ms(600000).await; fs::write(&path, "ran").unwrap(); }
async fn recv_then_mark(rx: i64, path: String) -> String {
    let m = sync::channel_recv(rx).await;
    fs::write(&path, "ran").unwrap();
    m.unwrap_or(String::from("closed"))
}
async fn read_then_mark(fd: i64, path: String) -> String {
    let data = net::read(fd, 100).await;
    fs::write(&path, "ran").unwrap();
    data
}
async fn accept_one(l: i64) -> i64 { net::tcp_accept(l).await }
async fn run_sleep() -> i64 {
    let out = process::run("/bin/sleep", vec![String::from("600")]).await;
    out.code
}
fn ms_since(start: i64) -> i64 { (time::monotonic_ns() - start) / 1000000 }

async fn main() {
    let dir = std::env::args()[1].clone();
    let port = std::env::args()[2].parse_i64().unwrap();
    let marker = format!("{}/marker", dir);

    // abort stops at the waiting point: what follows never runs
    let h = task::spawn(late_write(marker.clone()));
    time::sleep_ms(20).await;
    let t = time::monotonic_ns();
    h.abort();
    println!("abort sleep: {} fast={}", h.await.unwrap_err(), ms_since(t) < 500);

    let rx = sync::channel_new();
    let h = task::spawn(recv_then_mark(rx, marker.clone()));
    time::sleep_ms(20).await;
    h.abort();
    println!("abort recv: {}", h.await.is_err());

    // timeout: sleep, channel, socket read, accept, process
    let t = time::monotonic_ns();
    let r = task::timeout(50, recv_then_mark(rx, marker.clone())).await;
    println!("timeout recv: {} {}", r.unwrap_err(), ms_since(t) < 500);
    let l = net::tcp_listen("127.0.0.1", port);
    let t = time::monotonic_ns();
    println!("timeout accept: {} {}", task::timeout(50, accept_one(l)).await.is_err(), ms_since(t) < 500);
    let client = net::tcp_connect("127.0.0.1", port, 1000);
    let server = net::tcp_accept(l);
    let t = time::monotonic_ns();
    println!("timeout read: {} {}", task::timeout(50, read_then_mark(server, marker.clone())).await.is_err(), ms_since(t) < 500);
    let h = task::spawn(read_then_mark(server, marker.clone()));
    time::sleep_ms(20).await;
    h.abort();
    println!("abort read: {}", h.await.is_err());
    net::write(client, "still here");
    println!("socket usable: {}", net::read(server, 100));
    let t = time::monotonic_ns();
    println!("timeout process: {} {}", task::timeout(100, run_sleep()).await.is_err(), ms_since(t) < 1000);
    let h = task::spawn(run_sleep());
    time::sleep_ms(50).await;
    let t = time::monotonic_ns();
    h.abort();
    println!("abort process: {} {}", h.await.is_err(), ms_since(t) < 1000);
    println!("nothing ran after a stop: {}", !fs::exists(&marker));

    // select! does not lose what a losing arm did not take
    let a = sync::channel_new();
    let b = sync::channel_new();
    for i in 0..50 {
        sync::channel_send(a, format!("a{}", i));
        sync::channel_send(b, format!("b{}", i));
    }
    let mut got = 0;
    for i in 0..60 {
        select! {
            m = sync::channel_recv(a) => { if m.is_some() { got += 1; } }
            m = sync::channel_recv(b) => { if m.is_some() { got += 1; } }
        }
    }
    while sync::channel_try_recv(a).is_some() { got += 1; }
    while sync::channel_try_recv(b).is_some() { got += 1; }
    println!("select kept all: {}", got);

    // managed values in and out of tasks
    let job = Job { name: String::from("build"), parts: vec![String::from("x"), String::from("y")] };
    let copy = job.clone();
    let h = task::spawn(async move { copy.describe().await });
    println!("method: {} {}", h.await.unwrap(), job.describe().await);
    let mut handles: Vec<JoinHandle<String>> = Vec::new();
    for i in 0..5 {
        let name = format!("n{}", i);
        handles.push(task::spawn(async move { time::sleep_ms(5).await; name }));
    }
    let mut all = String::new();
    for h in handles { all.push_str(&h.await.unwrap()); }
    println!("many: {}", all);
    for i in 0..20 {
        let owned = vec![format!("dropped {}", i)];
        task::spawn(async move { owned });
        let h = task::spawn(async move { time::sleep_ms(600000).await; String::from("never") });
        h.abort();
    }
    let mut w = Worker { label: String::from("w"), handle: None };
    w.handle = Some(task::spawn(async { loop { time::sleep_ms(10).await; } }));
    if let Some(h) = &w.handle { println!("running: {}", !h.is_finished()); h.abort(); }

    // nested: join! inside a timeout stops both
    let t = time::monotonic_ns();
    let r = task::timeout(50, both()).await;
    println!("timeout join: {} {}", r.is_err(), ms_since(t) < 500);
    let n: i64 = 7;
    let h = task::spawn(async move {
        let s = task::timeout(10, async { time::sleep_ms(500).await; 1 }).await;
        if s.is_err() { n + 1 } else { n }
    });
    println!("inner timeout: {}", h.await.unwrap());
    let h = task::spawn_blocking(move || poll_forever());
    time::sleep_ms(20).await;
    h.abort();
    println!("blocking loop left: {}", h.await.is_err());
    println!("loop under timeout: {}", task::timeout(30, poll_forever()).await.is_err());
    let h = task::spawn(twice_later(4));
    println!("handle under timeout: {}", task::timeout(300000, h).await.unwrap().unwrap());
    let mut slow = task::spawn(twice_later(600000));
    println!("handle too slow: {}", task::timeout(20, &mut slow).await.is_err());
    select! {
        _ = &mut slow => println!("unexpected"),
        _ = time::sleep_ms(20) => println!("still running: {}", !slow.is_finished()),
    }
    slow.abort();
    let h1 = task::spawn(twice_later(1));
    let h2 = task::spawn(twice_later(2));
    let (a, b) = join!(h1, h2);
    println!("joined handles: {} {}", a.unwrap(), b.unwrap());
    net::close(client); net::close(server); net::close(l);
}
fn poll_forever() -> i64 {
    let mut n = 0;
    while n >= 0 { time::sleep_ms(5); n += 1; }
    n
}
async fn twice_later(n: i64) -> i64 { time::sleep_ms(n).await; n * 2 }
async fn both() { let _ = join!(time::sleep_ms(500000), time::sleep_ms(600000)); }
