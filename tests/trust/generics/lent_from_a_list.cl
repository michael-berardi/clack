fn a1<'a>(v: &'a [String]) -> &'a String { let b = &v[0]; b }
fn a2<'a>(v: &'a [String]) -> &'a String { let mut b = &v[0]; if v.len() > 1 { b = &v[1]; } b }
fn a3<'a>(v: &'a [String]) -> &'a String { let mut b = &v[0]; for x in v { b = x; } b }
fn a4<'a>(v: &'a [String]) -> &'a String { let mut b = &v[0]; for x in v.iter() { if x > b { b = x; } } b }
fn main() { let v = vec!["b".to_string(), "c".to_string()]; println!("{}", a1(&v)); println!("{}", a2(&v)); println!("{}", a3(&v)); println!("{}", a4(&v)); println!("{:?}", v); }
