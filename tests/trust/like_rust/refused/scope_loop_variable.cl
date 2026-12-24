// CL4005
fn main() { std::thread::scope(|s| { for i in 0..3 { s.spawn(|| println!("{}", i)); } }); }
