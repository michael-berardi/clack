// What a trait does for a Box, also of a dyn, is not what it does for what is in there.
use std::io::{Read, Write, BufRead, Cursor, BufReader, BufWriter};
trait Go { fn go(self) -> String where Self: Sized; fn n(&self) -> i32; }
impl Go for i32 { fn go(self) -> String { format!("i{}", self) } fn n(&self) -> i32 { *self } }
impl<T: Go + ?Sized> Go for Box<T> { fn go(self) -> String { format!("box {}", (*self).n()) } fn n(&self) -> i32 { (**self).n() + 100 } }
fn w(o: &mut dyn Write) { let mut b = BufWriter::new(o); writeln!(b, "hey").unwrap(); }
fn r(o: &mut dyn Read) -> String { let mut s = String::new(); o.take(2).read_to_string(&mut s).unwrap(); s }
fn main() {
    let b: Box<dyn Go> = Box::new(5i32); println!("{} {}", b.n(), b.go()); println!("{}", 5i32.go());
    let mut v = Vec::new(); w(&mut v); println!("{:?}", v);
    let mut c = Cursor::new("abcdef"); println!("{} {}", r(&mut c), r(&mut c));
    let l: Box<dyn BufRead> = Box::new(BufReader::new(Cursor::new("x\ny\n"))); for x in l.lines() { println!("{}", x.unwrap()); }
}
