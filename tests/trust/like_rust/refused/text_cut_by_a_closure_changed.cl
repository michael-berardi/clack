// CL4004
fn main() { let mut t = format!("{}{}", 12, " a text long enough for the heap"); let r = t.strip_prefix(|c: char| c == '1').unwrap(); t.clear(); println!("{:?}", r); }
