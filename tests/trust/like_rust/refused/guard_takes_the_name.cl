// CL4003
fn eats(v: Vec<i32>) -> bool { v.len() > 5 }
fn pick(v: Vec<i32>) -> usize { match v { a if eats(a) => 1, b => b.len() } }
fn main() { println!("{}", pick(vec![1])); }
