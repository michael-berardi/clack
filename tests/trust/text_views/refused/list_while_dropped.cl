// CL4004
fn w(s: &str) -> Vec<&str> { s.split(" ").collect() } fn main() { let s = String::from("a b"); let v = w(&s); drop(s); println!("{:?}", v); }
