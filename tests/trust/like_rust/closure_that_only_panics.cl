fn need(a: &[String]) -> Result<Option<String>, String> { if a.is_empty() { return Err("no".into()); } Ok(Some(a[0].clone())) }
fn export(args: &[String], lookup: &dyn Fn(&str) -> Result<Option<String>, String>) -> Result<Option<String>, String> { let Some(p) = need(args)? else { return Ok(None) }; match lookup(&p)?.map(|v| v.trim().to_string()) { Some(v) => Ok(Some(v)), None => Err(p) } }
fn main() { let a = vec!["N".to_string()]; println!("{:?}", export(&[], &|_| panic!("x")).is_err()); }
