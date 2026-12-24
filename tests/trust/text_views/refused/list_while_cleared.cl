// CL4004
fn main() { let mut s = String::from("a b"); let w: Vec<&str> = s.split(" ").collect(); s.clear(); println!("{:?}", w); }
