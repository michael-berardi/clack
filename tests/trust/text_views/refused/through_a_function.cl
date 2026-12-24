// CL4004
fn id(s: &str) -> &str { s }
fn main() { let s = String::from("abc"); let t = id(&s); drop(s); println!("{}", t); }
