// CL4005
fn longest<T: PartialOrd>(v: Vec<T>) -> &T { &v[0] } fn main() { println!("{}", longest(vec![1])); }
