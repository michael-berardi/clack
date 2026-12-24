// CL6001
fn id<'a>(x: &'a &'a i64) -> &'a &'a i64 { x }
fn main() { let v = vec![1i64, 2]; let z = &v[0]; let mut o: &&i64 = &z; for n in v.iter() { o = id(&n); } println!("{}", o); }
