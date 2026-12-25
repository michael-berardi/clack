// CL4004
fn main() { let mut s = "xyz".to_string(); let t: &[u8] = s.as_bytes(); s.push_str("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"); println!("{:?}", t); }
