// CL4004
fn main() { let mut v = vec![(1, 2)]; let q = match v.first() { Some(w) => { let (a, _) = w; Some(a) } None => None }; v[0].0 = 7; println!("{:?}", q); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
