// CL4004
fn main() { let mut s = String::from("ab:down"); let w = s.trim(); let r = &w[1..]; s.push('x'); println!("{}", r); }
