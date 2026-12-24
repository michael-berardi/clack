// CL4005
struct P { x: i32 }
fn main() { let p = P { x: 1 }; let r = &p; let s = std::thread::spawn(move || r.x); println!("{}", s.join().unwrap()); }
