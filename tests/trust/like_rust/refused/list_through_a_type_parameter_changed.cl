// CL4004
fn same<X>(x: X) -> X { x }
fn main() { let mut o = vec![1, 2]; let r = same(&o); o.push(3); println!("{:?}", r); }
