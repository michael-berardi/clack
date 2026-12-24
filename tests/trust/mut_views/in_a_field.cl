struct W<'a> { buf: &'a mut [u8], n: usize }
impl<'a> W<'a> { fn put(&mut self, b: u8) { self.buf[self.n] = b; self.n += 1; } fn rest(&mut self) -> &mut [u8] { &mut self.buf[self.n..] } }
fn main() { let mut b = [0u8; 6]; { let mut w = W { buf: &mut b[1..5], n: 0 }; w.put(1); w.put(2); w.rest()[0] = 9; w.rest().fill(7); } println!("{:?}", b); }
