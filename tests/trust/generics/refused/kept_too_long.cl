// CL4005
fn keep<'a, T>(v: &'a mut Vec<&'a T>, t: &'a T) { v.push(t); } fn main() { let mut v: Vec<&String> = Vec::new(); { let s = "a".to_string(); keep(&mut v, &s); } println!("{}", v.len()); }
