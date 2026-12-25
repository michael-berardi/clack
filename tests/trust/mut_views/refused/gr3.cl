// CL3003
// rustc: error[E0308]
fn g<'a>(v: &'a mut [String]) -> &'a mut Vec<String> { v } fn main() { let mut v = vec![String::new()]; g(&mut v).push("a".into()); println!("{:?}", v); }
