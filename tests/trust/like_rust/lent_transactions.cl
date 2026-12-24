struct Conn { n: i32 } struct Tx<'a> { c: &'a mut Conn } impl<'a> std::ops::Deref for Tx<'a> { type Target = Conn; fn deref(&self) -> &Conn { self.c } }
impl Conn { fn tx(&mut self) -> Result<Tx<'_>, String> { self.n += 1; Ok(Tx { c: self }) } fn q(&self) -> i32 { self.n } }
fn store(c: &Conn, k: i32) -> i32 { c.q() + k } fn only(t: &Tx<'_>) -> i32 { store(t, 5) + t.q() }
fn retry<T>(mut op: impl FnMut() -> Result<T, String>) -> Result<T, String> { match op() { Ok(v) => Ok(v), Err(_) => op() } }
fn ingest(db: &mut Conn) -> Result<Vec<i32>, String> { let ss = vec![1, 2]; let op = || -> Result<Vec<i32>, String> { let tx = db.tx()?; let mut ch = Vec::new(); for s in &ss { ch.push(store(&tx, *s)); ch.push(only(&tx)); } Ok(ch) }; retry(op) }
fn main() { let mut c = Conn { n: 0 }; println!("{:?} {}", ingest(&mut c), c.n); let mut o = || { c.n += 5; c.n }; println!("{}", o()); println!("{}", c.n); }
