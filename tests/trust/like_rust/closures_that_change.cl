struct Conn { n: i32 } struct Tx<'a> { c: &'a mut Conn }
impl Conn { fn tx(&mut self) -> Result<Tx<'_>, String> { self.n += 1; Ok(Tx { c: self }) } }
fn retry<T>(mut op: impl FnMut() -> Result<T, String>) -> Result<T, String> { match op() { Ok(v) => Ok(v), Err(_) => op() } }
fn once<T>(op: impl FnOnce(&mut Vec<i32>) -> T) -> T { let mut v = vec![1, 2, 3]; let r = op(&mut v); println!("{:?}", v); r }
fn ingest(db: &mut Conn) -> Result<Vec<i32>, String> { let ss = vec![1, 2]; let op = || -> Result<Vec<i32>, String> { let tx = db.tx()?; let mut ch = Vec::new(); for s in &ss { ch.push(tx.c.n + s); } if tx.c.n < 2 { return Err("again".into()); } Ok(ch) }; retry(op) }
fn fields(text: &str) -> Vec<String> { let mut all = Vec::new(); for record in text.split(';') { let field = |key: char| record.split(',').find_map(|part| part.strip_prefix(key)); if matches!(field('c'), Some("a" | "b")) { all.push(field('p').unwrap_or("-").to_string()); } } all }
fn codes(l: &str) -> bool { let has = |n: &[&str]| n.iter().any(|x| l.contains(x)); let code = |codes: &[&str]| l.split(|c: char| !c.is_ascii_alphanumeric()).any(|t| codes.contains(&t)); has(&["429 "]) || code(&["429"]) }
fn main() {
    let mut c = Conn { n: 0 }; println!("{:?} {}", ingest(&mut c), c.n);
    println!("{:?} {} {}", fields("ca,p12;cx,p3;cb;p4,ca"), codes("a-429"), codes("a429"));
    let mut pruned = 0usize; let up = |v: &mut Vec<i32>| { let Some(first) = v.first_mut() else { return false }; *first += 9; let n = v.len(); v.retain(|x| *x > 2); pruned = n - v.len(); true }; println!("{}", once(up)); println!("{}", pruned);
}
