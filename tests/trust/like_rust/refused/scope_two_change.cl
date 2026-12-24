// CL4004
fn main() { let mut v = vec![1]; std::thread::scope(|s| { s.spawn(|| v.push(1)); s.spawn(|| v.push(2)); }); println!("{:?}", v); }
