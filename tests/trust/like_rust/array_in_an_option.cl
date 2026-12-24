fn first(x: &Option<[u8; 1]>) -> u8 { match x { Some(t) => t[0], None => 0 } }
fn len<T: AsRef<[u8]>>(x: &Option<T>) -> usize { match x { Some(t) => t.as_ref().len(), None => 0 } }
fn main() { println!("{} {}", first(&Some([4])), len(&Some([1u8]))); if let Some(t) = &Some([1, 2]) { println!("{:?}", t); } }
