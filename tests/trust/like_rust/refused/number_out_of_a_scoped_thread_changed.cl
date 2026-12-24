// CL4004
fn main() { let mut v = vec![1, 2]; let r = std::thread::scope(|s| s.spawn(|| &v[1]).join().unwrap()); v.push(3); println!("{}", r); }
