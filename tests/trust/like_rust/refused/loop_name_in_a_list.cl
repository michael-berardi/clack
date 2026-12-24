// CL4005
fn main() { let v = vec![1i64, 2]; let mut l: Vec<&&i64> = vec![]; for n in v.iter() { l.push(&n); } println!("{} {}", l[0], l.len()); }
