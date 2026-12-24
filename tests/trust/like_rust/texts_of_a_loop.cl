use std::path::PathBuf;
#[derive(Debug)] struct Out { v: Vec<String>, m: String } impl Out { fn new(names: &[&str], m: String) -> Out { Out { v: names.iter().map(|s| s.to_string()).collect(), m } } }
const N: [&str; 2] = ["a", "b"]; fn read(p: PathBuf) -> Result<Vec<u8>, String> { if p.ends_with("b") { Err("no".into()) } else { Ok(vec![1]) } }
fn go(reasons: &[String]) -> Result<Vec<(&'static str, Vec<u8>)>, Out> { let mut c = Vec::new(); for &name in N.iter() { let stopped = |m: String| Out::new(&[name], m); let x = read(PathBuf::from("/x").join(name)).map_err(stopped)?; if x.is_empty() { return Err(stopped(format!("m {name}"))); } c.push((name, x)); } let _ = reasons; Ok(c) }
fn each() -> Result<usize, Out> { let mut cs = Vec::new(); for &name in N.iter() { cs.push((name, vec![1u8], Some(3))); } let mut n = 0; for (name, c, id) in cs { inst(name, &c, &id).map_err(|m| Out::new(&[name], m))?; n += 1; } Ok(n) }
fn inst(n: &str, _c: &[u8], id: &Option<i32>) -> Result<(), String> { if n == "b" { Err(format!("{:?}", id)) } else { Ok(()) } }
fn main() { println!("{:?} {:?}", go(&[]), each()); }
