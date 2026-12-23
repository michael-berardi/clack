// CL4004
fn wipe(v: &mut Vec<Vec<i64>>) -> i64 { *v = Vec::new(); 5 } fn main() { let mut v = vec![vec![1], vec![3]]; v[1].push(wipe(&mut v)); println!("{:?}", v); }
