// tokio::net and tokio::io: sockets in tasks, and that a wait for one ends when the task is stopped or its time is up.
use std::io;
use std::net::SocketAddr;
use std::sync::Arc;
use std::time::{Duration, Instant};
use tokio::io::{AsyncBufReadExt, AsyncRead, AsyncReadExt, AsyncWrite, AsyncWriteExt, BufReader};
use tokio::net::{TcpListener, TcpStream, UnixListener, UnixStream};
use tokio::time::{sleep, timeout};

const MOST: usize = 1 << 20;

async fn read_frame<R: AsyncRead + Unpin>(from: &mut R) -> io::Result<Vec<u8>> {
    let n = from.read_u32().await? as usize;
    if n == 0 || n > MOST { return Err(io::Error::new(io::ErrorKind::InvalidData, format!("invalid frame length: {n}"))); }
    let mut b = vec![0_u8; n];
    from.read_exact(&mut b).await?;
    Ok(b)
}
async fn write_frame<W: AsyncWrite + Unpin>(to: &mut W, b: &[u8]) -> io::Result<()> {
    to.write_u32(b.len() as u32).await?;
    to.write_all(b).await?;
    to.flush().await
}
async fn serve(l: UnixListener) -> io::Result<usize> {
    let mut n = 0;
    loop {
        let (mut s, _) = l.accept().await?;
        let b = read_frame(&mut s).await?;
        n += b.len();
        if b == b"stop" { return Ok(n); }
        write_frame(&mut s, &[b"got ".to_vec(), b].concat()).await?;
    }
}
fn quick(t: Instant) -> bool { t.elapsed() < Duration::from_secs(5) }

async fn names() {
    let all: Vec<SocketAddr> = tokio::net::lookup_host(("127.0.0.1", 80)).await.unwrap().take(33).collect();
    println!("{:?}", all);
    let r = timeout(Duration::from_secs(20), tokio::net::lookup_host(("localhost", 81))).await;
    println!("{}", r.unwrap().unwrap().all(|a| a.ip().is_loopback() && a.port() == 81));
    println!("{}", timeout(Duration::from_secs(20), tokio::net::lookup_host("no.such.host.invalid:1")).await.unwrap().is_err());
    println!("{}", tokio::net::lookup_host("nothing").await.err().unwrap());
}
async fn numbers() {
    let (mut a, mut b) = UnixStream::pair().unwrap();
    a.write_u8(200).await.unwrap(); a.write_i8(-3).await.unwrap(); a.write_u16(65000).await.unwrap(); a.write_u16_le(258).await.unwrap();
    a.write_u32(4000000000).await.unwrap(); a.write_i32(-7).await.unwrap(); a.write_u32_le(66051).await.unwrap(); a.write_u64(18446744073709551615).await.unwrap();
    a.write_i64(-9).await.unwrap(); a.write_i64_le(10).await.unwrap();
    println!("{} {} {} {}", b.read_u8().await.unwrap(), b.read_i8().await.unwrap(), b.read_u16().await.unwrap(), b.read_u16_le().await.unwrap());
    println!("{} {} {} {}", b.read_u32().await.unwrap(), b.read_i32().await.unwrap(), b.read_u32_le().await.unwrap(), b.read_u64().await.unwrap());
    println!("{} {}", b.read_i64().await.unwrap(), b.read_i64_le().await.unwrap());
    a.write_all(&[1, 2]).await.unwrap();
    a.shutdown().await.unwrap();
    println!("{:?}", b.read_u32().await.map_err(|e| (e.kind(), e.to_string())));
    b.write_all(b"back").await.unwrap();
    drop(b);
    let mut rest = Vec::new();
    println!("{} {:?}", a.read_to_end(&mut rest).await.unwrap(), rest);
    println!("{}", a.write_all(&vec![0u8; MOST]).await.is_err());
}
async fn halves() {
    let l = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let at = l.local_addr().unwrap();
    let server = tokio::spawn(async move {
        let (s, from) = l.accept().await.unwrap();
        let (r, mut w) = s.into_split();
        let mut lines = BufReader::new(r).lines();
        let mut n = 0;
        while let Some(line) = lines.next_line().await.unwrap() { n += 1; w.write_all(format!("{}: {}\n", n, line).as_bytes()).await.unwrap(); }
        from.ip().is_loopback()
    });
    let mut s = TcpStream::connect(at).await.unwrap();
    println!("{}", s.peer_addr().unwrap() == at);
    let (mut r, mut w) = s.split();
    w.write_all(b"one\ntwo\r\nthree").await.unwrap();
    w.shutdown().await.unwrap();
    let mut text = String::new();
    r.read_to_string(&mut text).await.unwrap();
    println!("{:?} {}", text, server.await.unwrap());
    let (a, mut b) = UnixStream::pair().unwrap();
    let (_r, w) = a.into_split();
    drop(w);
    println!("{}", b.read(&mut [0u8; 8]).await.unwrap());
}
async fn stopped(dir: &str) {
    let t = Instant::now();
    let (mut a, mut b) = UnixStream::pair().unwrap();
    println!("{}", timeout(Duration::from_millis(30), a.read_u32()).await.is_err());
    println!("{}", timeout(Duration::from_millis(30), read_frame(&mut a)).await.is_err());
    // nobody reads, so there is no room at some point
    println!("{}", timeout(Duration::from_millis(100), b.write_all(&vec![7u8; 8 * MOST])).await.is_err());
    let path = format!("{}/s", dir);
    let l = Arc::new(UnixListener::bind(&path).unwrap());
    println!("{}", timeout(Duration::from_millis(30), l.accept()).await.is_err());
    let held = l.clone();
    let h = tokio::spawn(async move { held.accept().await.is_ok() });
    sleep(Duration::from_millis(30)).await;
    h.abort();
    println!("{}", h.await.is_err());
    println!("{}", Arc::strong_count(&l));
    let (mut c, d) = UnixStream::pair().unwrap();
    let h = tokio::spawn(async move { let mut d = d; let mut b = [0u8; 4]; d.read_exact(&mut b).await.is_ok() });
    sleep(Duration::from_millis(30)).await;
    h.abort();
    println!("{}", h.await.is_err());
    println!("{}", c.read(&mut [0u8; 1]).await.unwrap());  // what the stopped task held is closed
    println!("{}", quick(t));
}
async fn main_part(dir: &str) {
    let path = format!("{}/v.sock", dir);
    let l = UnixListener::bind(&path).unwrap();
    println!("{}", l.local_addr().unwrap().as_pathname().is_some());
    let server = tokio::spawn(serve(l));
    for word in ["a", "bc"] {
        let mut s = UnixStream::connect(&path).await.unwrap();
        write_frame(&mut s, word.as_bytes()).await.unwrap();
        println!("{:?}", String::from_utf8(read_frame(&mut s).await.unwrap()).unwrap());
    }
    let mut s = UnixStream::connect(&path).await.unwrap();
    println!("{}", s.peer_cred().unwrap().pid() == Some(std::process::id() as i32));
    write_frame(&mut s, b"stop").await.unwrap();
    println!("{:?}", server.await.unwrap().unwrap());
    println!("{:?}", UnixStream::connect(&path).await.err().map(|e| e.kind()));
}
async fn chosen() {
    let (mut a, mut b) = UnixStream::pair().unwrap();
    let mut buf = [0u8; 16];
    tokio::select! {
        r = a.read(&mut buf) => println!("read {:?}", r.is_ok()),
        _ = sleep(Duration::from_millis(30)) => println!("nothing came"),
    }
    b.write_all(b"xyz").await.unwrap();
    tokio::select! {
        r = a.read(&mut buf) => println!("read {}", r.unwrap()),
        _ = sleep(Duration::from_secs(20)) => println!("nothing came"),
    }
    println!("{:?}", a.try_read(&mut buf).err().map(|e| e.kind()));
    println!("{}", b.try_write(b"now").unwrap());
    a.readable().await.unwrap();
    println!("{}", a.try_read(&mut buf).unwrap());
    let mut child = tokio::process::Command::new("echo").arg("version 1").stdout(std::process::Stdio::piped()).spawn().unwrap();
    let mut out = Vec::new();
    child.stdout.take().unwrap().take(7).read_to_end(&mut out).await.unwrap();
    println!("{:?} {}", String::from_utf8_lossy(&out), child.wait().await.unwrap().success());
}
#[tokio::main]
async fn main() {
    let dir = std::env::args().nth(1).unwrap();
    names().await;
    numbers().await;
    halves().await;
    stopped(&dir).await;
    main_part(&dir).await;
    chosen().await;
}
