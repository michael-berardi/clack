// CL4005
fn main() { let t; { let s = String::from("abc"); t = &s[1..]; } println!("{}", t); }
