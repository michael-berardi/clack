// CL4004
fn main() { let s = String::from("a b"); let v: Vec<&str> = s.split(" ").collect(); let x = v[0]; drop(v); println!("{}", x); drop(s); println!("{}", x); }
