// Addresses, sockets of std and of tokio, and addresses as JSON.
use std::net::{IpAddr, Ipv4Addr, Ipv6Addr, SocketAddr, SocketAddrV4, TcpListener, TcpStream, ToSocketAddrs};
use std::time::Duration;
use std::io::{Read, Write, BufRead, BufReader};
use tokio::io::{AsyncBufReadExt, AsyncReadExt, AsyncWriteExt};
#[derive(serde::Serialize, serde::Deserialize, Debug, PartialEq, Clone)]
struct Peer { ip: IpAddr, v4: Ipv4Addr, at: SocketAddr, more: Option<Ipv6Addr> }
fn first(a: impl ToSocketAddrs) -> Option<SocketAddr> { a.to_socket_addrs().ok()?.next() }
fn show(r: std::io::Result<SocketAddr>) -> String { match r { Ok(a) => format!("{} {}", a.ip(), a.port() > 0), Err(e) => e.to_string() } }
fn blocking() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap(); let at = l.local_addr().unwrap(); println!("{}", show(l.local_addr()));
    let t = std::thread::spawn(move || { let (s, from) = l.accept().unwrap(); assert!(from.ip().is_loopback()); let mut r = BufReader::new(s.try_clone().unwrap()); let mut line = String::new(); r.read_line(&mut line).unwrap(); let mut s = s; s.write_all(line.to_uppercase().as_bytes()).unwrap(); });
    let mut s = TcpStream::connect_timeout(&at, Duration::from_secs(5)).unwrap(); println!("{} {}", s.peer_addr().unwrap() == at, show(s.local_addr()));
    s.set_read_timeout(Some(Duration::from_secs(5))).unwrap(); s.write_all(b"hi there\n").unwrap(); let mut got = String::new(); s.read_to_string(&mut got).unwrap(); println!("{:?}", got); t.join().unwrap();
    println!("{:?}", TcpStream::connect_timeout(&at, Duration::from_secs(5)).map(|_| ()).map_err(|e| e.kind()));
    println!("{:?}", TcpStream::connect_timeout(&at, Duration::from_secs(0)).map(|_| ()).map_err(|e| (e.kind(), e.to_string())));
    println!("{:?} {:?}", first("127.0.0.1:80"), first(("127.0.0.1", 81))); println!("{:?}", first((Ipv4Addr::LOCALHOST, 82))); println!("{:?}", first(at) == Some(at)); println!("{:?}", first("localhost:83").map(|a| a.port()));
    println!("{:?}", "nope".to_socket_addrs().map(|_| ()).map_err(|e| e.to_string())); println!("{:?}", first("[::1]:9"));
}
fn names() {
    let p = Peer { ip: "10.0.0.7".parse().unwrap(), v4: Ipv4Addr::new(1, 2, 3, 4), at: "[2001:db8::1]:443".parse().unwrap(), more: Some(Ipv6Addr::LOCALHOST) };
    let j = serde_json::to_string(&p).unwrap(); println!("{}", j); println!("{}", serde_json::from_str::<Peer>(&j).unwrap() == p); println!("{:?}", p);
    println!("{:?}", serde_json::from_str::<Peer>(r#"{"ip":"x","v4":"1.2.3.4","at":"1.1.1.1:1","more":null}"#).map_err(|e| e.to_string()));
    println!("{:?}", serde_json::from_str::<SocketAddr>("\"1.1.1.1\"").map_err(|e| e.to_string())); println!("{:?}", serde_json::from_str::<Ipv4Addr>("\"1.1.1\"").map_err(|e| e.to_string()));
    for t in ["7", "null", "[1]", "\"::1\"", "\"::g\" "] { println!("{:?} {:?}", serde_json::from_str::<IpAddr>(t).map_err(|e| e.to_string()), serde_json::from_str::<Vec<Ipv6Addr>>(&format!("[{}, 1]", t)).map_err(|e| e.to_string())); }
    println!("{:?} {:?}", "1.2.3".parse::<IpAddr>().map_err(|e| e.to_string()), "1.2.3.4".parse::<SocketAddr>().map_err(|e| e.to_string()));
    let a = SocketAddr::new(IpAddr::V4(Ipv4Addr::UNSPECIFIED), 8080); match a { SocketAddr::V4(v) => println!("v4 {} {}", v.ip(), v.port()), SocketAddr::V6(v) => println!("v6 {}", v.ip()) } println!("{}", SocketAddrV4::new(Ipv4Addr::BROADCAST, 1));
    match a.ip() { IpAddr::V4(v) => println!("{:?} {}", v.octets(), v.is_private()), IpAddr::V6(v) => println!("{:?}", v.segments()) }
}
async fn later() {
    let mut all: Vec<SocketAddr> = tokio::net::lookup_host("127.0.0.1:99").await.unwrap().collect(); println!("{:?}", all); all = tokio::net::lookup_host(("localhost", 5)).await.unwrap().filter(|a| a.is_ipv4()).collect(); println!("{:?}", all);
    println!("{}", tokio::net::lookup_host("no.such.name.invalid:1").await.is_err());
    let (mut a, mut b) = tokio::net::UnixStream::pair().unwrap();
    a.write_u32(70000).await.unwrap(); a.write_all(b"one\ntwo\nrest").await.unwrap(); a.flush().await.unwrap(); a.shutdown().await.unwrap();
    println!("{}", b.read_u32().await.unwrap()); let mut two = [0u8; 2]; b.read_exact(&mut two).await.unwrap(); println!("{:?}", two);
    let mut r = tokio::io::BufReader::new(b); let mut line = String::new(); println!("{} {:?}", r.read_line(&mut line).await.unwrap(), line); let mut lines = r.lines(); while let Some(l) = lines.next_line().await.unwrap() { println!("{}", l); }
    let l = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap(); let at = l.local_addr().unwrap();
    let t = tokio::spawn(async move { let (s, _) = l.accept().await.unwrap(); let (r, mut w) = s.into_split(); let mut r = tokio::io::BufReader::new(r); let mut out = Vec::new(); r.read_until(b';', &mut out).await.unwrap(); w.write_all(&out).await.unwrap(); w.shutdown().await.unwrap(); let mut rest = Vec::new(); r.read_to_end(&mut rest).await.unwrap(); rest.len() });
    let mut s = tokio::net::TcpStream::connect(at).await.unwrap(); println!("{}", s.peer_addr().unwrap() == at); { let (mut r, mut w) = s.split(); w.write_all(b"abc;defgh").await.unwrap(); let mut got = String::new(); r.read_to_string(&mut got).await.unwrap(); println!("{}", got); w.shutdown().await.unwrap(); } println!("{}", t.await.unwrap());
    println!("{:?}", tokio::net::TcpStream::connect(at).await.map(|_| ()).map_err(|e| e.kind()));
    let (mut c, _d) = tokio::net::UnixStream::pair().unwrap(); let mut one = [0u8; 1]; println!("{}", tokio::time::timeout(Duration::from_millis(30), c.read(&mut one)).await.is_err());
    let h = tokio::spawn(async move { let mut b = [0u8; 4]; c.read_exact(&mut b).await.map(|_| ()).map_err(|e| e.kind()) }); tokio::time::sleep(Duration::from_millis(20)).await; h.abort(); println!("{}", h.await.unwrap_err().is_cancelled());
    let (mut x, y) = tokio::net::UnixStream::pair().unwrap(); drop(y); let mut b = [0u8; 4]; println!("{:?}", x.read_exact(&mut b).await.map(|_| ()).map_err(|e| (e.kind(), e.to_string())));
    let p = std::env::temp_dir().join(format!("net-{}", std::process::id())); let ul = tokio::net::UnixListener::bind(&p).unwrap(); let q = p.clone(); let t = tokio::spawn(async move { let mut s = tokio::net::UnixStream::connect(&q).await.unwrap(); s.write_u32(9).await.unwrap(); s.write_u8(3).await.unwrap(); s.read_u8().await.unwrap() });
    let (mut s, _) = ul.accept().await.unwrap(); println!("{} {}", s.read_u32().await.unwrap(), s.read_u8().await.unwrap()); s.write_u8(200).await.unwrap(); println!("{}", t.await.unwrap()); std::fs::remove_file(&p).unwrap();
}
#[tokio::main]
async fn main() { blocking(); names(); later().await; }
