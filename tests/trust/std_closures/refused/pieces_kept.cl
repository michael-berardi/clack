// CL4005 A piece of `chunks_mut` does not outlive its turn of the loop yet
use std::thread;
fn main() {
    let mut a = vec![0; 6];
    thread::scope(|s| { for c in a.chunks_mut(2) { s.spawn(move || { c[0] = 1; }); } });
    println!("{:?}", a);
}
