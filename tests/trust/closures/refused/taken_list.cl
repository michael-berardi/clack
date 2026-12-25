// CL4003
fn main() { let v = vec!["a".to_string()]; let mut it = v.into_iter(); println!("{:?}", it.next()); println!("{}", v.len()); }
