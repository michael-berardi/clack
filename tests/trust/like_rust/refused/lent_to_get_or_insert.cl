// CL4004
#[derive(Debug)]
struct O { a: Vec<i64> }
fn main() { let o = O { a: vec![5, 6] }; let mut k: Option<&O> = None; let r = *k.get_or_insert(&o); drop(o); println!("{:?}", r); }
