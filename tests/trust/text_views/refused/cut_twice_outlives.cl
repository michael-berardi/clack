// CL4005
fn main() { let r: &str; { let s = String::from("ab:down"); let w = s.trim(); r = &w[1..]; } println!("{}", r); }
