// CL4004
#[derive(Debug)]
struct O { a: Vec<i64> }
fn main() { let o = O { a: vec![5, 6] }; let mut k: Option<&O> = Some(&o); let r = std::mem::replace(&mut k, None); drop(o); println!("{:?}", r); }
