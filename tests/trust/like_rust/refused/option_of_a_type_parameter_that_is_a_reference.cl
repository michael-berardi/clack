// CL4004
fn some<X>(x: X) -> Option<X> { Some(x) }
fn main() { let mut o = vec![format!("a{}", 1)]; let r = some(&o[0]); o.clear(); println!("{:?}", r); }
