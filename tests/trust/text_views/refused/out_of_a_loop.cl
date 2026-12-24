// CL4005
fn main() { let mut b = ""; for i in 0..2 { let s = format!("{} x", i); for w in s.split(" ") { b = w; } } println!("{}", b); }
