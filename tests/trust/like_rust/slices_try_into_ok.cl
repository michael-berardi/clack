fn f(b: &[u8]) -> Option<i32> { Some(i32::from_ne_bytes(b.get(..4)?.try_into().ok()?)) } fn main() { println!("{:?} {:?}", f(&[1, 0, 0, 0, 5]), f(&[1])); }
