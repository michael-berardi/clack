// CL4004
struct P { name: String, n: i64 }
fn main() { let mut v = vec![P { name: "a".into(), n: 1 }]; let w = &v; let mut r = None; for x in w { if x.n > 0 { r = Some(&x.name); } } v.clear(); println!("{:?}", r); }
