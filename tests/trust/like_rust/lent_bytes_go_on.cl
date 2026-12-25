// `*b = &b[n..]` of a `&mut &[u8]`: what b refers to is lent, and not b.
struct R<'a> { b: &'a [u8] }
impl<'a> R<'a> { fn take(&mut self, n: usize) -> &'a [u8] { let (a, b) = self.b.split_at(n); self.b = b; a } fn skip(&mut self, n: usize) { self.b = &self.b[n..]; } }
fn on(b: &mut &[u8], n: usize) { *b = &b[n..]; }
fn more() {
    let v = b"abcdefgh".to_vec(); let mut r = R { b: &v }; let x = r.take(2); r.skip(1); let y = r.take(2); println!("{:?} {:?} {:?}", x, y, r.b);
    let mut c: &[u8] = &v; on(&mut c, 3); println!("{:?}", c); on(&mut c, 2); println!("{:?} {:?}", c, v.len());
    let mut s: &str = "one two"; s = &s[4..]; println!("{}", s);
    while let Some((f, rest)) = c.split_first() { println!("{}", f); c = rest; }
}
trait Eat { fn eat(&mut self, n: usize) -> usize; }
impl Eat for &[u8] { fn eat(&mut self, n: usize) -> usize { *self = &self[n..]; self.len() } }
fn go<E: Eat>(mut e: E) -> usize { e.eat(1); e.eat(1) }
fn main() {
    let v = b"abcdef".to_vec();
    let mut c: &[u8] = &v;
    println!("{}", c.eat(2)); println!("{:?}", c);
    println!("{}", go(c)); println!("{:?}", c);
    println!("{}", go(&v[3..])); println!("{:?}", v);
    more();
}
