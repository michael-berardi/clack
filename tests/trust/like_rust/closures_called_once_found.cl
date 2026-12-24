struct Db { n: i64 }
impl Db { fn add(&mut self, x: i64) { self.n += x; } }
fn read(ok: bool) -> Result<Vec<(String, i64)>, String> { if ok { Ok(vec![("a".to_string(), 1), ("b".to_string(), 2)]) } else { Err("no".to_string()) } }
fn go(db: &mut Db) -> Result<Vec<String>, String> {
    let rows = read(true)?;
    let operation = || -> Result<Vec<String>, String> {
        let mut out = Vec::new();
        for (a, n) in rows { db.add(n); out.push(a); }
        Ok(out)
    };
    operation().map_err(|e| format!("warning: {e}"))
}
fn same<T>(x: T) -> T { x }
fn main() { let mut d = Db { n: 0 }; println!("{:?} {}", go(&mut d), same(d.n)); }
