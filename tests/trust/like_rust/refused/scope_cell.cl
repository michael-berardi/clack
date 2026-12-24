// CL3003
fn main() { let c = std::cell::Cell::new(1); std::thread::scope(|s| { s.spawn(|| c.set(2)); s.spawn(|| c.set(3)); }); println!("{:?}", c); }
