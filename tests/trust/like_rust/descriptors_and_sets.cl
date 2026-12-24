// File descriptors that are owned and lent, Command::exec, arg0 and process_group, JoinSet, runtimes and deadlines of tokio.
use std::os::fd::{AsRawFd, BorrowedFd, FromRawFd, IntoRawFd, OwnedFd};
use std::os::unix::process::CommandExt;
use std::os::unix::net::UnixStream;
use std::io::{Read, Write};
use tokio::task::JoinSet;
use tokio::time::{timeout, timeout_at, Duration, Instant};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
fn fds() {
    let (a, mut b) = UnixStream::pair().unwrap(); let own: OwnedFd = a.into(); let n = own.as_raw_fd(); println!("{}", n > 2);
    let lent = unsafe { BorrowedFd::borrow_raw(n) }; println!("{}", lent.as_raw_fd() == n);
    let mut f = std::fs::File::from(own); f.write_all(b"hey").unwrap(); let raw = f.into_raw_fd(); let again = unsafe { OwnedFd::from_raw_fd(raw) }; drop(again);
    let mut s = String::new(); b.read_to_string(&mut s).unwrap(); println!("{}", s);
    let out = std::process::Command::new("/bin/sh").arg0("mine").args(["-c", "echo $0"]).process_group(0).output().unwrap(); println!("{}", String::from_utf8_lossy(&out.stdout).trim());
    let e = std::process::Command::new("/no/such").exec(); println!("{:?}", e.kind());
}
fn main() {
    fds();
    let rt = tokio::runtime::Builder::new_current_thread().enable_all().build().unwrap();
    println!("{}", rt.block_on(async { let mut set = JoinSet::new(); for i in 0..4u64 { set.spawn(async move { tokio::time::sleep(Duration::from_millis(i * 200)).await; if i == 2 { panic!("two"); } i }); } let mut s = String::new(); while let Some(r) = set.join_next().await { s += &match r { Ok(n) => n.to_string(), Err(e) => format!("[{}]", e.is_panic()) }; } s }));
    let rt = tokio::runtime::Runtime::new().unwrap();
    rt.block_on(async {
        println!("{}", timeout_at(Instant::from_std(std::time::Instant::now()) + Duration::from_millis(20), tokio::time::sleep(Duration::from_secs(5))).await.is_err());
        let probe = async { tokio::time::sleep(Duration::from_secs(5)).await; 3 }; println!("{:?}", timeout(Duration::from_millis(20), probe).await.is_err());
        let l = tokio::net::TcpListener::bind(("127.0.0.1", 0)).await.unwrap(); let at = l.local_addr().unwrap();
        let h = tokio::spawn(async move { let (mut s, _) = l.accept().await.unwrap(); let n = s.read_u32().await.unwrap(); let mut b = vec![0u8; n as usize]; s.read_exact(&mut b).await.unwrap(); s.write_all(&b).await.unwrap(); if n == 3 { panic!("closes it"); } });
        let mut c = tokio::net::TcpStream::connect(at).await.unwrap(); c.write_u32(3).await.unwrap(); c.write_all(b"abc").await.unwrap(); let mut s = String::new(); println!("{:?}", timeout(Duration::from_secs(10), c.read_to_string(&mut s)).await.is_ok()); println!("{} {}", s, h.await.is_err());
    });
}
