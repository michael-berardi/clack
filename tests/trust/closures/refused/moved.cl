// CL4003
fn main() { let s = "a".to_string(); let f = move || s.len(); println!("{}", s); println!("{}", f()); }
