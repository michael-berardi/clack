// CL4004
#[derive(Debug)]
struct O { a: Vec<i64> }
fn main() { let o = O { a: vec![5, 6] }; let mut k: Option<&O> = None; k.replace(&o); drop(o); println!("{:?}", k); }
