// CL4004
fn main() { let v = vec![String::from("a")]; std::thread::scope(|s| { s.spawn(|| { println!("{:?}", v); }); drop(v); }); }
