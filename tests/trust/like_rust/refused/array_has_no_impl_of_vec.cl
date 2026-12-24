// CL3003
trait Bytes { fn list(&self) -> usize; }
impl Bytes for Vec<u8> { fn list(&self) -> usize { self.len() } }
fn length<T: Bytes>(x: T) -> usize { x.list() }
fn main() { println!("{}", length([0u8; 3])); }
