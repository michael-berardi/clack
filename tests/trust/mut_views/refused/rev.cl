// CL4004
// rustc: error[E0502]
fn main() { let mut v = vec![String::new()]; let mut all = Vec::new(); for x in v.iter_mut().rev() { all.push(x); } let r = &v[0]; all[0].push('c'); println!("{}", r); }
