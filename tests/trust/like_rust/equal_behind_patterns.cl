#[derive(Debug, Clone, PartialEq)] struct S { n: i32 }
fn read(n: i32) -> Result<Option<Vec<u8>>, String> { match n { 0 => Err("no".into()), 1 => Ok(None), _ => Ok(Some(vec![n as u8])) } }
fn save<V: Clone + PartialEq>(held: &Option<Result<Option<V>, String>>, value: Option<V>) -> Result<i32, String> { match held.as_ref() { Some(Ok(existing)) if existing == &value => return Ok(1), Some(Err(e)) => return Err(e.clone()), _ => {} } Ok(2) }
fn main() { let original = Some(vec![2u8]); for i in 0..4 { println!("{}", matches!(read(i), Ok(ref current) if current == &original)); }
 println!("{:?} {:?} {:?} {:?}", save(&None, Some(S { n: 1 })), save(&Some(Ok(Some(S { n: 1 }))), Some(S { n: 1 })), save(&Some(Err("e".into())), Some(3)), save(&Some(Ok(None)), Some(3))); }
