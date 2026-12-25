use std::iter; mod other { pub fn once(n: i64) -> i64 { n } pub fn go() -> i64 { once(3) } }
fn all(v: impl Iterator<Item = String>) -> String { v.collect::<Vec<_>>().join("-") }
fn n<'a>(v: impl IntoIterator<Item = &'a str>) -> usize { v.into_iter().map(|s| s.len()).sum() }
fn main() { let s = String::from("x"); println!("{} {} {}", all(iter::once(s.clone())), all(iter::repeat_n(s.clone(), 3)), all(iter::empty()));
  println!("{} {}", n(iter::once(s.as_str())), n(iter::empty())); println!("{}", other::go()); let one = iter::once(5); for x in one { println!("{x}"); } }
