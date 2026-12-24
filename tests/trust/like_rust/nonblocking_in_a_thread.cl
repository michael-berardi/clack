// What the program made nonblocking says at once that there is nothing, in a thread as well.
use std::io::{ErrorKind, Read, Write}; use std::net::{TcpListener, TcpStream};
fn main() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap(); let at = l.local_addr().unwrap(); l.set_nonblocking(true).unwrap();
    println!("{:?}", l.accept().map(|_| ()).map_err(|e| e.kind()));
    let t = std::thread::spawn(move || {
        println!("{:?}", l.accept().map(|_| ()).map_err(|e| e.kind()));
        let mut c = TcpStream::connect(at).unwrap();
        let (mut s, _) = loop { match l.accept() { Ok(x) => break x, Err(e) if e.kind() == ErrorKind::WouldBlock => std::thread::yield_now(), Err(e) => panic!("{e}") } };
        s.set_nonblocking(true).unwrap(); let mut b = [0u8; 4];
        println!("{:?}", s.read(&mut b).map_err(|e| e.kind()));
        s.set_nonblocking(false).unwrap(); c.write_all(b"abcd").unwrap(); s.read_exact(&mut b).unwrap(); println!("{:?}", b);
    });
    t.join().unwrap();
}
