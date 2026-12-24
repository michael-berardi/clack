fn add<T: Clone>(v: &mut Vec<T>, x: &[T]) -> Vec<T> { v.extend_from_slice(x); x.to_vec() }
fn main() { let mut v = vec!["a".to_string()]; let w = add(&mut v, &["b".to_string()]); println!("{:?} {:?}", v, w); let mut n = vec![1u8]; println!("{:?}", add(&mut n, b"xy")); println!("{:?}", n); }
