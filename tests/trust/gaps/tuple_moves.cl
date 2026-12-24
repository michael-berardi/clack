struct D { name: String }
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.name); } }
fn d(n: &str) -> D { D { name: n.to_string() } }
fn pair() -> (D, i64) { let a = d("a"); (a, 1) }
fn two() -> (D, D) { let x = d("x"); let y = d("y"); println!("made"); (x, y) }
fn opt(b: bool) -> Option<(D, String)> { let a = d("o"); if b { return Some((a, "s".to_string())); } None }
fn texts() -> (String, Vec<String>) { let s = "abc".to_string(); let v = vec![s.clone(), "q".to_string()]; (s, v) }
fn res() -> Result<(D, D), String> { let a = d("r1"); let b = d("r2"); Ok((a, b)) }
fn main() {
    let (a, n) = pair(); println!("{} {}", a.name, n);
    let t = two(); println!("{}", t.0.name);
    if let Some((o, s)) = opt(true) { println!("{} {}", o.name, s); }
    println!("{}", opt(false).is_none());
    let (s, v) = texts(); println!("{} {:?}", s, v);
    let r = res().unwrap(); println!("{}{}", r.0.name, r.1.name);
    println!("end");
}
