// CL4004
fn find(v: &Vec<String>, f: fn(&String) -> bool) -> Option<&String> { for x in v { if f(x) { return Some(x); } } None }
fn long(s: &String) -> bool { s.len() > 0 }
fn main() { let mut v = vec!["a".to_string()]; let r = find(&v, long); v.clear(); println!("{:?}", r); }
