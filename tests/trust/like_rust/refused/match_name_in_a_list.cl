// CL4005
fn main() { let v = vec![3i64, 2]; let mut l: Vec<&&i64> = vec![]; match v.first() { Some(n) => l.push(&n), None => {} } println!("{}", l[0]); }
