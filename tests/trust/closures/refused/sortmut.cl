// CL4004
fn main() { let mut v = vec![2, 1]; v.sort_by(|a, b| { v.push(1); a.cmp(b) }); println!("{}", v.len()); }
