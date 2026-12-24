trait P { fn run(&mut self, x: i64) -> i64; fn boxed(self) -> Box<dyn P> where Self: Sized + 'static { Box::new(self) } }
struct M(i64); struct A { n: i64 }
impl P for A { fn run(&mut self, x: i64) -> i64 { self.n += 1; x + self.n } }
impl P for M { fn run(&mut self, x: i64) -> i64 { x * self.0 } }
fn bb(p: impl P + 'static) -> Box<dyn P> { Box::new(p) }
fn main() { let mut b = bb(M(3)); println!("{}", b.run(2)); let mut c = A { n: 1 }.boxed(); println!("{}", c.run(2)); }
