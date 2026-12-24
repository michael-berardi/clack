use std::io::{self, Read, BufRead, Cursor, BufReader};
struct Rd { n: u8 }
impl Read for Rd { fn read(&mut self, b: &mut [u8]) -> io::Result<usize> { if self.n == 0 || b.is_empty() { return Ok(0); } self.n -= 1; b[0] = b'0' + self.n; Ok(1) } }
fn head(r: &mut impl Read) -> io::Result<[u8; 2]> { let mut b = [0u8; 2]; r.read_exact(&mut b)?; Ok(b) }
fn lines<R: BufRead>(r: R) -> Vec<String> { r.lines().map(|l| l.unwrap()).collect() }
fn boxed<'a>(b: &'a [u8]) -> Box<dyn Read + 'a> { Box::new(b) }
fn main() -> io::Result<()> {
    let v = b"PK\x01\x02rest of it".to_vec();
    let mut r: &[u8] = &v;
    let h = head(&mut r)?; println!("{:?} {}", h, r.len());
    let h = head(&mut r)?; println!("{:?} {}", h, r.len());
    let mut s = String::new(); println!("{} {}", r.read_to_string(&mut s)?, s); println!("{}", r.is_empty());
    println!("{:?}", head(&mut r).map_err(|e| e.kind()));
    println!("{:?}", lines(&b"a\nb\r\nc"[..])); println!("{:?}", lines(Cursor::new("x\ny").chain(&b"z\n"[..])));
    let mut all = String::new(); Rd { n: 3 }.chain(Rd { n: 2 }).read_to_string(&mut all)?; println!("{}", all);
    let mut all = String::new(); boxed(&v[4..]).take(4).read_to_string(&mut all)?; println!("{}", all);
    let mut b = BufReader::new(&v[4..]); let mut w = Vec::new(); b.read_until(b' ', &mut w)?; println!("{:?} {}", w, v.len());
    let mut c: &[u8] = b"one two"; c.consume(4); println!("{:?}", c.fill_buf()?);
    let x: Vec<u8> = v.iter().copied().take(2).chain([7u8, 8]).collect(); println!("{:?}", x);
    Ok(())
}
