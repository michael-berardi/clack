// CL4004
fn main() { let mut s = "xyz".to_string(); let mut v: Vec<&[u8]> = vec![]; v.push(&s.as_bytes()[1..]); s = "q".to_string(); println!("{:?} {}", v, s); }
