use std::io::{BufRead, BufReader, BufWriter, Cursor, Read, Seek, SeekFrom, Write};
use std::marker;
struct Pen<W: Write + Seek> { to: W }
impl<W: Write + Seek> Pen<W> {
    fn new(to: W) -> Pen<W> { Pen { to: to } }
    fn back(&mut self) -> std::io::Result<u64> { self.to.write_all(b"abcdef")?; self.to.seek(SeekFrom::Start(1))?; self.to.write_all(b"X")?; self.to.stream_position() }
}
fn size<S: Seek>(mut s: S) -> std::io::Result<u64> { let was = s.stream_position()?; let n = s.seek(SeekFrom::End(0))?; s.seek(SeekFrom::Start(was))?; Ok(n) }
struct Typed<S> { n: i64, kind: std::marker::PhantomData<S> }
struct Other<S> { kind: marker::PhantomData<S>, more: core::marker::PhantomData<(S, u8)> }
fn made<S>() -> Typed<S> { Typed { n: 1, kind: std::marker::PhantomData::<S> } }
fn main() {
    let path = std::env::temp_dir().join(format!("clack-seek-{}", std::process::id()));
    let mut pen = Pen::new(BufWriter::new(std::fs::File::create(&path).unwrap()));
    println!("{}", pen.back().unwrap());
    drop(pen);
    println!("{}", std::fs::read_to_string(&path).unwrap());
    let mut r = BufReader::with_capacity(4, std::fs::File::open(&path).unwrap());
    println!("{}", size(&mut r).unwrap());
    let mut b = [0u8; 2]; r.read_exact(&mut b).unwrap();
    println!("{:?} {} {}", b, r.stream_position().unwrap(), r.capacity());
    r.seek(SeekFrom::Current(1)).unwrap(); r.read_exact(&mut b).unwrap(); println!("{:?}", b);
    r.seek_relative(-3).unwrap(); let mut s = String::new(); r.read_to_string(&mut s).unwrap(); println!("{}", s);
    r.rewind().unwrap(); s.clear(); r.read_line(&mut s).unwrap(); println!("{}", s);
    println!("{}", size(&mut r).unwrap());
    let mut c = BufReader::new(Cursor::new(b"one\ntwo\n".to_vec())); let mut l = String::new(); c.read_line(&mut l).unwrap();
    println!("{:?} {:?}", l, std::str::from_utf8(c.buffer())); println!("{}", c.stream_position().unwrap());
    c.seek(SeekFrom::End(-4)).unwrap(); l.clear(); c.read_line(&mut l).unwrap(); println!("{:?}", l);
    println!("{:?}", c.seek(SeekFrom::Current(-100)).is_err());
    std::fs::remove_file(&path).unwrap();
    let t: Typed<i32> = Typed { n: 7, kind: std::marker::PhantomData }; let o = Other::<i32> { kind: marker::PhantomData, more: core::marker::PhantomData };
    println!("{} {} {:?} {:?}", t.n, made::<String>().n, o.kind == marker::PhantomData, 0); let _ = t.kind;
}
