// CL4005
fn main() { let t; { let s = "xyz".to_string(); t = &s.as_bytes()[1..]; } println!("{:?}", t); }
