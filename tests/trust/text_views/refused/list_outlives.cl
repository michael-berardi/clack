// CL4005
fn main() { let mut v: Vec<&str> = Vec::new(); { let s = String::from("a b"); for w in s.split(" ") { v.push(w); } } println!("{:?}", v); }
