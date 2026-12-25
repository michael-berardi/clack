// CL4004
struct P { n: String }
fn find(v: &Vec<P>, f: impl Fn(&P) -> bool) -> Option<&P> { for x in v { if f(x) { return Some(x); } } None }
fn main() { let mut v = vec![P { n: "a".to_string() }]; let r = find(&v, |k| k.n.len() > 0); v.clear(); println!("{}", r.is_some()); }
