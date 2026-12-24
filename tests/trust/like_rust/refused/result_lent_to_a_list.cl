// CL4005
fn main() { let mut l: Vec<&Result<i64, bool>> = vec![]; { let n: Result<i64, bool> = Ok(4); l.push(&n); } println!("{:?}", l); }
