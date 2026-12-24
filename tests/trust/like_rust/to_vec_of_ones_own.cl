struct Buf { v: Vec<u8> }
impl Buf { fn to_vec(&self) -> Vec<u8> { let mut w = self.v.to_vec(); w.push(0); w } }
fn to_vec(n: i64) -> Vec<i64> { vec![n] }
fn a(v: &[&[u8]]) -> Vec<Vec<u8>> { v.iter().map(|x| x.to_vec()).collect() }
fn main() { println!("{:?} {:?} {:?}", a(&[b"q"]), Buf { v: vec![1] }.to_vec(), to_vec(3)); }
