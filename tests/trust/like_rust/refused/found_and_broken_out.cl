// CL4004
fn main() { let mut v = vec!["a".to_string()]; let w = &v; let r = 'a: { for x in w { if x.len() > 0 { break 'a Some(x); } } None }; v.clear(); println!("{:?}", r); }
