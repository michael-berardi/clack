// CL4005
fn main() { std::thread::scope(|s| { let v = vec![1, 2]; s.spawn(|| println!("{:?}", v)); }); }
