// CL4004
fn main() { let mut s = String::from("ab:down"); let w = &s[1..]; let r = w.trim(); s.push('x'); println!("{}", r); }
