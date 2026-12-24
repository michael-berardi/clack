// CL4004
trait P { fn put(&mut self, v: usize); }
impl P for Vec<usize> { fn put(&mut self, v: usize) { self.push(v); } }
fn main() { let mut l = vec![vec![1usize]]; l[0].put({ l.clear(); 3 }); println!("{}", l.len()); }
