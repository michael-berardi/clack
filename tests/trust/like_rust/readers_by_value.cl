// A trait whose method takes `self`, on a `&mut dyn`, a `&mut Box<dyn>` and a Box.
trait Rd { fn rd(&mut self) -> i32; fn all(&mut self) -> i32 { self.rd() + self.rd() } fn lim(self, n: i32) -> Lim<Self> where Self: Sized { Lim { r: self, n } } }
struct Lim<R> { r: R, n: i32 }
impl<R: Rd> Rd for Lim<R> { fn rd(&mut self) -> i32 { self.n -= 1; if self.n < 0 { 0 } else { self.r.rd() } } }
impl<R: Rd + ?Sized> Rd for &mut R { fn rd(&mut self) -> i32 { (**self).rd() } }
impl<R: Rd + ?Sized> Rd for Box<R> { fn rd(&mut self) -> i32 { (**self).rd() } }
struct C { n: i32 } impl Rd for C { fn rd(&mut self) -> i32 { self.n += 1; self.n } }
fn mk() -> Box<dyn Rd> { Box::new(C { n: 0 }) }
fn dy(d: &mut dyn Rd) -> i32 { d.lim(1).all() + d.rd() }
fn main() { let mut b = mk(); println!("{}", (&mut b).lim(3).all()); println!("{}", b.rd()); println!("{}", mk().lim(1).all()); let mut c = C { n: 5 }; println!("{} {}", dy(&mut c), c.n); println!("{} {}", dy(&mut *b), dy(&mut b)); }
