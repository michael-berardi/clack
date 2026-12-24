// CL4004
fn main() { let mut s = "xyz".to_string(); let t = &s.as_bytes()[1..]; s.push_str("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"); println!("{:?}", t); }
