struct Conn { n: i32 } impl Conn { fn tx(&mut self) -> Result<i32, String> { self.n += 1; Ok(self.n) } }
fn store(db: &mut Conn, sessions: Vec<String>) -> Result<Vec<String>, String> { let operation = || -> Result<Vec<String>, String> { let tx = db.tx()?; let mut c = Vec::new(); for s in sessions { c.push(format!("{s}{tx}")); } Ok(c) }; operation().map_err(|e| format!("warning: {e}")) }
fn main() { let mut c = Conn { n: 0 }; println!("{:?} {}", store(&mut c, vec!["a".into()]), c.n); }
