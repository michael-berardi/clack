trait AsB { fn b(&self) -> Vec<u8>; }
impl AsB for Vec<u8> { fn b(&self) -> Vec<u8> { self.to_vec() } }
impl AsB for str { fn b(&self) -> Vec<u8> { self.as_bytes().to_vec() } }
impl<T: AsB + ?Sized> AsB for &T { fn b(&self) -> Vec<u8> { (**self).b() } }
fn dec<T: AsB>(t: T) -> Result<Vec<u8>, String> { Ok(t.b()) }
fn one(token: &str) -> Option<Vec<u8>> { let e = token.split(".").nth(1)?; dec(e).ok() }
fn two(token: &str) -> Option<Vec<u8>> { let e = token.split('.').nth(1)?; let p = dec(e).or_else(|_| dec(e)).ok()?; Some(p) }
fn main() { println!("{:?} {:?}", one("a.bc.d"), two("a.bc.d")); }
