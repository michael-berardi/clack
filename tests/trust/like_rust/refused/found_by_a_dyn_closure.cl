// CL4004
fn find<'a>(v: &'a Vec<String>, f: &dyn Fn(&String) -> bool) -> Option<&'a String> { for x in v { if f(x) { return Some(x); } } None }
fn main() { let mut v = vec!["a".to_string()]; let r = find(&v, &|k| k.len() > 0); v.clear(); println!("{:?}", r); }
