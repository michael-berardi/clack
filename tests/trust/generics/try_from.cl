#[allow(unused_imports)] use std::convert::{TryFrom, TryInto};
struct Even(i64);
impl TryFrom<i64> for Even { type Error = String; fn try_from(n: i64) -> Result<Self, Self::Error> { if n % 2 == 0 { Ok(Even(n)) } else { Err(format!("{} is odd", n)) } } }
#[derive(Debug, PartialEq)] enum St { On, Off }
impl TryFrom<&str> for St { type Error = String; fn try_from(s: &str) -> Result<Self, Self::Error> { match s { "on" => Ok(St::On), "off" => Ok(St::Off), other => Err(format!("bad {}", other)) } } }

fn port(x: u64) -> Result<u16, std::num::TryFromIntError> { let p = u16::try_from(x)?; Ok(p) }
fn main() { match Even::try_from(3) { Ok(e) => println!("{}", e.0), Err(e) => println!("{}", e) } let r: Result<Even, String> = 4.try_into(); println!("{}", r.is_ok()); println!("{:?} {:?}", St::try_from("on"), St::try_from("x"));
  println!("{:?} {:?} {:?}", u8::try_from(255i64), u8::try_from(256i64), u8::try_from(-1i64)); println!("{:?} {:?}", i64::try_from(u64::MAX), usize::try_from(7i32)); println!("{:?} {:?}", port(80), port(70000)); println!("{}", port(70000).unwrap_err());
  let k: usize = 9i64.try_into().unwrap(); println!("{}", k); println!("{}", u32::try_from(-5i32).unwrap_or(3)); let b: Vec<u8> = vec![1, 2, 3, 4, 5]; let a: [u8; 4] = b[..4].try_into().unwrap(); println!("{:?}", a); let c: Result<[u8; 2], _> = b.as_slice().try_into(); println!("{:?}", c.is_err()); println!("{}", i32::try_from(b.len()).unwrap()); println!("{:?}", i8::try_from(-128i64)); println!("{:?}", u64::try_from(i64::MIN).is_err()); }
