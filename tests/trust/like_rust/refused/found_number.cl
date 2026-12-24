// CL4004
fn main() { let mut v = vec![1, 2, 3]; let w = &v; let mut r = None; for x in w { if *x > 1 { r = Some(x); } } v.clear(); println!("{:?}", r); }
