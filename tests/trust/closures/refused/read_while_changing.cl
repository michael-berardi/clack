// CL4004
fn main() { let mut v: Vec<i64> = vec![]; { let mut f: Box<dyn FnMut(i64)> = Box::new(|x| v.push(x)); f(1); println!("{}", v.len()); f(2); } }
