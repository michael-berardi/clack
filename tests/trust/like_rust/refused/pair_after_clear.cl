// CL4004
fn main() { let mut v = vec![(1, "a".to_string())]; let r: Vec<(&String, &i32)> = v.iter().map(|(a, b)| (b, a)).collect(); v.clear(); println!("{:?}", r); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
