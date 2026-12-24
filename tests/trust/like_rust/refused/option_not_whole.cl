// CL3004
fn a(o: Option<u8>) -> i32 { match o { Some(0..=9) => 1, Some(11..) => 2, None => 3 } } fn main() { println!("{}", a(None)); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
