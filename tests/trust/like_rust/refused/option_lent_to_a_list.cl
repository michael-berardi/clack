// CL4005
fn main() { let mut l: Vec<&Option<i64>> = vec![]; { let n: Option<i64> = Some(4); l.push(&n); } println!("{:?}", l); }
