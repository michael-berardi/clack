// CL4004
#[derive(Debug)]
struct O { a: Vec<i64> }
fn main() { let o = O { a: vec![5, 6] }; let mut v: Vec<&O> = vec![&o]; let w = std::mem::take(&mut v); drop(o); println!("{:?}", w); }
