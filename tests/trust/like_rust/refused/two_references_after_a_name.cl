// CL4005
fn main() { let v = vec![1i64]; let mut l: Vec<&&i64> = vec![]; { let n = &v[0]; l.push(&n); } println!("{}", l[0]); }
