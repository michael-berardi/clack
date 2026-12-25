// CL4005
fn main() { let v = vec![(3i64, 4i64), (2, 1)]; let mut l: Vec<&&i64> = vec![]; for (a, b) in v.iter() { if a > b { l.push(&a); } } println!("{}", l[0]); }
