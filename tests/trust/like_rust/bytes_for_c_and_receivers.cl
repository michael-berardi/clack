// CStr from bytes, a part of a list as addresses, and select! over receivers that a struct holds.
use std::ffi::{CStr, CString}; use std::net::ToSocketAddrs; use tokio::sync::{broadcast, watch};
struct S { rx: watch::Receiver<i64>, b: broadcast::Receiver<i32> }
fn os(buffer: &[u8]) -> Option<String> { let text = CStr::from_bytes_until_nul(buffer).ok()?; Some(text.to_str().ok()?.to_string()) }
#[tokio::main]
async fn main() {
    println!("{:?} {:?} {:?}", os(b"mac\0os\0"), os(b"none"), os(b"\0"));
    println!("{:?}", CStr::from_bytes_until_nul(b"x").map_err(|e| e.to_string()).map(|c| c.to_bytes().len()));
    println!("{:?}", CStr::from_bytes_with_nul(b"hello\0")); for t in [&b"he\0llo\0"[..], b"hello"] { match CStr::from_bytes_with_nul(t) { Ok(c) => println!("{:?}", c), Err(e) => println!("{}", e) } } println!("{:?}", CString::new("a").unwrap());
    let all = vec!["127.0.0.1:1".parse().unwrap(), "127.0.0.1:2".parse().unwrap()]; println!("{:?}", (&all[1..]).to_socket_addrs().unwrap().collect::<Vec<_>>());
    let (tx, rx) = watch::channel(1); let (bt, b) = broadcast::channel(4); let mut s = S { rx: rx, b: b };
    let ms = tokio::time::Duration::from_millis;
    for n in 0..4 { if n == 1 { tx.send(4).unwrap(); } if n == 2 { bt.send(7).unwrap(); } tokio::select! { m = s.rx.changed() => println!("{:?} {}", m.is_ok(), *s.rx.borrow()), r = s.b.recv() => println!("{:?}", r), _ = tokio::time::sleep(ms(30)) => println!("late") } }
}
