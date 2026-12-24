// CL4005
fn main() { let r = std::thread::scope(|s| { let v = vec![1, 2]; s.spawn(|| &v[1]).join().unwrap() }); println!("{}", r); }
