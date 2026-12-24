fn marks(n: i64) -> Result<Vec<String>, String> { if n > 0 { Ok(vec!["one".to_string(), "two two two".to_string()]) } else { Err("none".into()) } }
fn f(n: i64) -> Result<Vec<String>, String> { let p = marks(n)?; if p.is_empty() { return Err("empty".into()); } for (i, x) in p.iter().enumerate() { if x.len() > 5 { return Err(format!("{} is long: {}", i, x)); } } Ok(p) }
fn main() { println!("{:?} {:?}", f(1), f(0)); }
