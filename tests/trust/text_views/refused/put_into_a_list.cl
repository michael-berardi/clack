// CL4004
fn main() { let s = String::from("a b"); let mut v: Vec<&str> = s.lines().collect(); let t = String::from("q"); v[0] = &t; drop(t); println!("{:?}", v); }
