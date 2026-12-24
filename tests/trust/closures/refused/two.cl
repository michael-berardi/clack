// CL4004
fn main() { let mut n = 0; let v = vec![1, 2]; let c = v.iter().filter(|x| { n += 1; **x > 0 }).map(|x| x + n).count(); println!("{}", c); }
