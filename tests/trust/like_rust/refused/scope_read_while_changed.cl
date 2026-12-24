// CL4004
fn main() { let mut n = 0; std::thread::scope(|s| { let h = s.spawn(|| n += 1); println!("{}", n); h.join().unwrap(); }); }
