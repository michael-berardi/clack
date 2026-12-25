// TCP on Windows: times that are up, what would block, errors by their numbers, both halves, and a server for several at once.
use std::io::{BufRead, BufReader, ErrorKind, Read, Write};
use std::net::{Shutdown, TcpListener, TcpStream, ToSocketAddrs};
use std::time::{Duration, Instant};
fn main() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap(); let at = l.local_addr().unwrap();
    println!("{:?}", TcpListener::bind(at).err().map(|e| (e.kind(), e.raw_os_error())));
    let server = std::thread::spawn(move || {
        let mut hs = Vec::new();
        for _ in 0..8 {
            let (s, _) = l.accept().unwrap();
            hs.push(std::thread::spawn(move || { let mut w = s.try_clone().unwrap(); for line in BufReader::new(s).lines() { writeln!(w, "<{}>", line.unwrap()).unwrap(); } }));
        }
        for h in hs { h.join().unwrap(); }
        l
    });
    let hs: Vec<_> = (0..8).map(|i| std::thread::spawn(move || {
        let mut s = TcpStream::connect(at).unwrap(); s.set_nodelay(true).unwrap();
        for k in 0..50 { writeln!(s, "{} {}", i, k).unwrap(); }
        s.shutdown(Shutdown::Write).unwrap(); let mut t = String::new(); s.read_to_string(&mut t).unwrap(); t.lines().count()
    })).collect();
    println!("{}", hs.into_iter().map(|h| h.join().unwrap()).sum::<usize>());
    let l = server.join().unwrap();

    let mut s = TcpStream::connect(at).unwrap(); let (mut other, from) = l.accept().unwrap();
    println!("{}", from == s.local_addr().unwrap());
    s.set_read_timeout(Some(Duration::from_millis(60))).unwrap();
    let t = Instant::now(); let e = s.read(&mut [0u8; 4]).unwrap_err(); println!("{:?} {:?} {}", e.kind(), e.raw_os_error(), t.elapsed() >= Duration::from_millis(50));
    s.set_nonblocking(true).unwrap(); println!("{:?}", s.read(&mut [0u8; 4]).unwrap_err().kind() == ErrorKind::WouldBlock);
    s.set_nonblocking(false).unwrap(); s.set_read_timeout(None).unwrap();
    other.write_all(b"abcd").unwrap(); let mut b = [0u8; 4]; s.read_exact(&mut b).unwrap(); println!("{:?}", b);
    let data = vec![7u8; 3_000_000]; let w = std::thread::spawn(move || { other.write_all(&data).unwrap(); }); let mut got = Vec::new(); s.read_to_end(&mut got).unwrap(); w.join().unwrap(); println!("{}", got.len());
    drop(l);
    let e = TcpStream::connect(at).unwrap_err(); println!("{:?} {:?} {}", e.kind(), e.raw_os_error(), e);
    println!("{}", TcpStream::connect_timeout(&at, Duration::from_millis(300)).is_err());
    println!("{:?} {}", ("localhost", 80).to_socket_addrs().map(|mut a| a.any(|a| a.ip().is_loopback())).ok(), "no.such.host.invalid:80".to_socket_addrs().is_err());
}
