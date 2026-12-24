fn id2<'a, 'b>(x: &'b &'a [i64]) -> &'b &'a [i64] { x }
fn n(x: &&[i64]) -> usize { x.len() + x[0] as usize }
fn main() { let v = vec![1, 2, 3]; let a: &[i64] = &v; let b = &v[..]; let mut c = v.as_slice(); c = &c[1..]; println!("{} {} {} {:?}", n(&a), n(&b), n(&c), id2(&c)); }
