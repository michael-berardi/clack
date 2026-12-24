// CL4004
fn main() { let mut v = vec![1]; std::thread::scope(|s| { s.spawn(|| println!("{}", v.len())); v.push(2); }); println!("{:?}", v); }
