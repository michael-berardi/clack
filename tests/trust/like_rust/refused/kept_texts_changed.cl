// CL4004
fn main() { let mut v: Vec<Vec<String>> = vec![vec![String::from("some text that is long enough")]]; let mut kept: Vec<&str> = Vec::new(); for w in &v { for s in w { kept.push(s); } } v[0][0].push('c'); println!("{:?}", kept); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
