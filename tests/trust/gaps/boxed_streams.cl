use std::io::{Read, Write, BufRead, BufReader, Cursor};
fn all<R: Read>(r: &mut R) -> usize { let mut b = [0u8; 4]; let mut n = 0; loop { match r.read(&mut b) { Ok(0) => return n, Ok(k) => n += k, Err(_) => return 0 } } }
fn put<W: Write>(w: &mut W) { w.write_all(b"xyz").unwrap(); }
fn line<R: BufRead>(mut r: R) -> String { let mut s = String::new(); r.read_line(&mut s).unwrap(); s }
fn main() {
    let mut r: Box<dyn Read + Send> = Box::new(Cursor::new(b"hello you".to_vec()));
    println!("{}", all(&mut r));
    let mut r: Box<dyn Read> = Box::new(Cursor::new(b"hello you".to_vec()));
    let mut s = String::new(); r.read_to_string(&mut s).unwrap(); println!("{s}");

    let b: Box<dyn Read + Send> = Box::new(Cursor::new(b"l1\nl2\n".to_vec()));
    println!("{:?}", BufReader::new(b).lines().map(|l| l.unwrap()).collect::<Vec<_>>());
    let b: Box<dyn BufRead> = Box::new(Cursor::new(b"l1\nl2\n".to_vec()));
    println!("{:?}", line(b));
    let mut w: Box<dyn Write> = Box::new(Vec::new()); put(&mut w);
    let mut v: Vec<u8> = Vec::new(); { let w: &mut dyn Write = &mut v; w.write_all(b"q").unwrap(); } println!("{:?}", v);
}
