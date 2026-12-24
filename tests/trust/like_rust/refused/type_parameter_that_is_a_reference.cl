// CL4005
fn same<X>(x: X) -> X { x }
fn main() { let r; { let o = vec![1, 2]; r = same(&o[1]); } println!("{}", r); }
