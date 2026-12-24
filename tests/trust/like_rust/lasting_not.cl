struct D(i32);
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } }
const E: D = D(4);
use std::sync::atomic::{AtomicUsize, Ordering};
const Z: AtomicUsize = AtomicUsize::new(3);
fn main() { let r = &E; println!("{}", r.0); { let q = &D(5); println!("{}", q.0); } Z.store(9, Ordering::SeqCst); println!("{}", Z.load(Ordering::SeqCst));
  let m = &mut [1, 2, 3]; m[1] = 7; println!("{:?}", m); for i in 0..2 { let k = &mut [0u8; 3]; k[i] = 1; println!("{:?}", k); } }
