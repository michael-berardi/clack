// CL3003 Scoped threads are not there yet
use std::thread;
fn main() {
    let n = 3;
    thread::scope(|s| { s.spawn(|| println!("{}", n)); });
}
