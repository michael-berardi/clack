struct Db { on: bool, log: Vec<String> } struct Tx<'c> { conn: &'c Db, open: bool }
impl<'c> std::ops::Deref for Tx<'c> { type Target = Db; fn deref(&self) -> &Db { self.conn } }
impl<'c> Drop for Tx<'c> { fn drop(&mut self) { if self.open && self.conn.on { println!("rollback"); } } }
impl<'c> Tx<'c> { fn commit(mut self) -> Result<(), u8> { self.open = false; println!("commit"); Ok(()) } }
impl Db { fn start(&self) -> Result<(), u8> { if self.on { Ok(()) } else { Err(1) } } fn tx(&mut self) -> Result<Tx<'_>, u8> { self.start()?; Ok(Tx { conn: self, open: true }) } fn row(&self, n: u8) -> Result<Option<String>, u8> { if n > 8 { Err(n) } else { Ok(if n > 5 { Some(format!("{n}")) } else { None }) } } fn open(on: bool) -> Result<Db, u8> { Ok(Db { on, log: vec![] }) } }
async fn once<P, F>(n: u8, on: bool, post: P) -> Result<u8, String> where P: FnOnce() -> F, F: std::future::Future<Output = u8> {
  { let mut db = Db::open(on).map_err(|_| "open")?; db.log.push("x".into()); let tx = db.tx().map_err(|_| "busy")?; let cached: Option<String> = tx.row(n).map_err(|_| "read")?; if let Some(before) = cached { if before == "7" { return Err("used".into()); } return before.parse::<u8>().map_err(|_| "parse".into()); }
    tx.row(n + 1).map_err(|_| "write")?; tx.commit().map_err(|_| "commit")?; drop(db); }
  Ok(post().await) }
fn main() { let rt = tokio::runtime::Builder::new_current_thread().build().unwrap(); for (n, on) in [(1, true), (1, false), (6, true), (7, true), (9, true), (8, true)] { println!("{:?}", rt.block_on(once(n, on, || async { n + 100 }))); } }
