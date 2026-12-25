use std::io::{BufRead, BufReader, ErrorKind, Read, Write};
use std::net::{IpAddr, Ipv4Addr, Shutdown, SocketAddr, TcpListener, TcpStream, ToSocketAddrs};
use std::os::unix::net::{UnixListener, UnixStream};
use std::time::Duration;

fn fetch(host: &str, port: u16, timeout: Duration) -> Option<String> {
    let address = SocketAddr::new(host.parse::<IpAddr>().ok()?, port);
    let mut stream = TcpStream::connect_timeout(&address, timeout).ok()?;
    stream.set_read_timeout(Some(timeout)).ok()?;
    stream.set_write_timeout(Some(timeout)).ok()?;
    stream.write_all(b"ask\n").ok()?;
    let mut response = Vec::new();
    stream.take(100).read_to_end(&mut response).ok()?;
    Some(String::from_utf8_lossy(&response).to_string())
}

fn main() {
    let listener = TcpListener::bind("127.0.0.1:0").unwrap();
    let at = listener.local_addr().unwrap();
    println!("{} {} {}", at.ip(), at.is_ipv4(), at.port() != 0);
    let server = std::thread::spawn(move || {
        for _ in 0..4 {
            let (mut s, from) = listener.accept().unwrap();
            assert!(from.ip().is_loopback() && from.port() != 0);
            let mut line = String::new();
            BufReader::new(s.try_clone().unwrap()).read_line(&mut line).unwrap();
            s.write_all(format!("got {}", line).as_bytes()).unwrap();
            s.shutdown(Shutdown::Both).unwrap();
        }
    });
    println!("{:?}", fetch("127.0.0.1", at.port(), Duration::from_secs(5)));
    let all = [SocketAddr::from(([127, 0, 0, 1], 1)), at];
    let mut s = TcpStream::connect(&all[..]).unwrap();
    println!("{} {}", s.peer_addr().unwrap() == at, s.local_addr().unwrap().ip());
    s.write_all(b"two\n").unwrap();
    let mut text = String::new();
    s.read_to_string(&mut text).unwrap();
    println!("{:?}", text);
    for mut s in [TcpStream::connect(("localhost", at.port())).unwrap(), TcpStream::connect((Ipv4Addr::LOCALHOST, at.port())).unwrap()] {
        s.write_all(b"x\n").unwrap();
        let mut b = [0u8; 5];
        s.read_exact(&mut b).unwrap();
        println!("{:?}", b);
        println!("{}", s.read_exact(&mut b).unwrap_err());
    }
    server.join().unwrap();
    match TcpStream::connect(at) { Ok(_) => println!("connected"), Err(e) => println!("{} {:?}", e, e.kind()) }
    match TcpStream::connect_timeout(&at, Duration::from_secs(2)) { Ok(_) => println!("connected"), Err(e) => println!("{:?}", e) }
    match TcpStream::connect_timeout(&at, Duration::ZERO) { Ok(_) => println!("connected"), Err(e) => println!("{:?}", e) }
    match TcpStream::connect("no colon") { Ok(_) => println!("connected"), Err(e) => println!("{:?} {}", e, e) }
    match TcpStream::connect(&Vec::<SocketAddr>::new()[..]) { Ok(_) => println!("connected"), Err(e) => println!("{:?} {}", e, e) }
    match TcpListener::bind("256.0.0.1:x") { Ok(_) => println!("bound"), Err(e) => println!("{}", e) }
    match "no.such.host.invalid:80".to_socket_addrs() { Ok(_) => println!("found"), Err(e) => println!("{} {}", e.to_string().starts_with("failed to lookup address information: "), format!("{:?}", e).starts_with("Custom { kind: Uncategorized, error: \"failed to lookup")) }

    let taken = TcpListener::bind("127.0.0.1:0").unwrap();
    println!("{:?}", TcpListener::bind(taken.local_addr().unwrap()).err().map(|e| e.kind()));
    taken.set_nonblocking(true).unwrap();
    println!("{:?}", taken.accept().err().map(|e| e.kind() == ErrorKind::WouldBlock));

    let path = std::env::temp_dir().join(format!("clack-net-{}.sock", std::process::id()));
    let _ = std::fs::remove_file(&path);
    let unix = UnixListener::bind(&path).unwrap();
    println!("{}", unix.local_addr().unwrap().as_pathname() == Some(path.as_path()));
    let mut a = UnixStream::connect(&path).unwrap();
    let (mut b, from) = unix.accept().unwrap();
    println!("{:?} {} {}", from, from.is_unnamed(), a.peer_addr().unwrap().as_pathname().is_some());
    a.write_all(b"over there").unwrap();
    drop(a);
    let mut text = String::new();
    b.read_to_string(&mut text).unwrap();
    println!("{}", text);
    std::fs::remove_file(&path).unwrap();
    println!("{:?}", UnixStream::connect(&path).err().map(|e| e.kind()));
    println!("{:?}", UnixStream::connect("x".repeat(200)).err());
}
