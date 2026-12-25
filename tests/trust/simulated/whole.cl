use std::io::{Read, Write};
use std::sync::Arc;
use tokio::sync::{mpsc, oneshot, Semaphore};
use tokio::time::{sleep, timeout, interval, Duration, Instant};

fn main() {}

#[tokio::test(start_paused = true)]
async fn paused_hour() {
    let t = Instant::now();
    sleep(Duration::from_secs(3600)).await;
    assert_eq!(t.elapsed(), Duration::from_secs(3600));
    let mut every = interval(Duration::from_secs(60));
    for _ in 0..10 { every.tick().await; }
    assert_eq!(t.elapsed().as_secs(), 3600 + 540);
}
#[tokio::test(start_paused = true)]
async fn paused_timeout() {
    let (tx, mut rx) = mpsc::channel::<i64>(1);
    tokio::spawn(async move { sleep(Duration::from_secs(20)).await; let _ = tx.send(7).await; });
    assert!(timeout(Duration::from_secs(10), rx.recv()).await.is_err());
    assert_eq!(rx.recv().await, Some(7));
    let r = tokio::select! { _ = sleep(Duration::from_secs(5)) => 1, _ = sleep(Duration::from_secs(3)) => 2 };
    assert_eq!(r, 2);
}
#[test(simulated)]
fn permits() {
    std::task::block_on(async {
        let gate = Arc::new(Semaphore::new(1));
        let (tx, mut rx) = mpsc::channel::<i64>(2);
        for i in 0..2 { let gate = Arc::clone(&gate); let tx = tx.clone(); tokio::spawn(async move { let _p = gate.acquire().await.unwrap(); tx.send(i).await.unwrap(); }); }
        drop(tx);
        let mut all = 0;
        while let Some(i) = rx.recv().await { all += i + 1; }
        assert_eq!(all, 3);
    });
}
#[test(simulated)]
fn stuck_channel() {
    std::task::block_on(async {
        let (tx, rx) = oneshot::channel::<i64>();
        let h = tokio::spawn(async move { rx.await });
        let _keep = tx;
        let _ = h.await;
    });
}
#[test(simulated, files)]
fn files() {
    std::fs::write("a.txt", "one").unwrap();
    std::fs::create_dir_all("d/e").unwrap();
    std::fs::rename("a.txt", "d/e/b.txt").unwrap();
    assert!(std::fs::read_to_string("a.txt").is_err());
    let mut f = std::fs::OpenOptions::new().append(true).open("d/e/b.txt").unwrap();
    f.write_all(b" two").unwrap();
    drop(f);
    assert_eq!(std::fs::read_to_string("d/e/b.txt").unwrap(), "one two");
    let mut names = Vec::new();
    for e in std::fs::read_dir("d").unwrap() { names.push(e.unwrap().file_name().to_string_lossy().to_string()); }
    assert_eq!(names.len(), 1);
    assert_eq!(std::fs::metadata("d/e/b.txt").unwrap().len(), 7);
    assert!(std::fs::remove_dir("d").is_err());
    std::fs::remove_dir_all("d").unwrap();
    assert!(!std::path::Path::new("d").exists());
    let mut s = String::new();
    std::fs::write("/tmp/x", "abc").unwrap();
    std::fs::File::open("/tmp/x").unwrap().read_to_string(&mut s).unwrap();
    assert_eq!(s, "abc");
    std::fs::copy("/tmp/x", "/tmp/y").unwrap();
    assert_eq!(std::fs::canonicalize("/tmp/../tmp/y").unwrap().to_str(), Some("/tmp/y"));
}
fn save(text: &str) -> Result<(), std::io::Error> {
    std::fs::write("state.new", text)?;
    std::fs::rename("state.new", "state")?;
    Ok(())
}
#[test(simulated, faults)]
fn saves() {
    let first = save("1").is_ok();
    if first { let _ = save("2"); let now = std::fs::read_to_string("state"); if let Ok(t) = now { assert!(t == "1" || t == "2"); } }
}
#[test(simulated, faults)]
fn saves_badly() {
    if std::fs::write("s", "1").is_ok() { let _ = std::fs::write("s", "2"); if let Ok(t) = std::fs::read_to_string("s") { assert!(t == "1" || t == "2", "lost: {:?}", t); } }
}
#[test(simulated)]
fn network() { let _ = std::net::TcpStream::connect("127.0.0.1:9"); }
#[test(simulated)]
fn program() { let _ = std::process::Command::new("ls").output(); }
extern "C" { #[axiom] fn abs(x: i32) -> i32; }
#[test(simulated)]
fn c_call() { assert_eq!(unsafe { abs(-3) }, 3); }
#[test(simulated)]
#[should_panic(expected = "late")]
fn panics() { std::thread::sleep(Duration::from_secs(9)); panic!("too late"); }
