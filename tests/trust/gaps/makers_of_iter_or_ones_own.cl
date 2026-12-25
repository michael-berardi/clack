mod a { use std::iter::once; pub fn go() { let v: Vec<i32> = once(1).chain(vec![2, 3]).collect(); println!("{v:?}"); } }
mod b { fn once(a: i32) -> i32 { a * 10 } pub fn go() { println!("{}", once(4)); } }
mod c { use std::iter::{self, repeat as again}; pub fn go() { let s: String = again('x').take(4).collect(); println!("{s} {}", iter::once(5).count()); } }
fn main() { a::go(); b::go(); c::go(); let mut n = 0; let v: Vec<i32> = { use std::iter::from_fn; from_fn(|| { n += 1; if n < 4 { Some(n) } else { None } }).collect() }; println!("{v:?}"); }
