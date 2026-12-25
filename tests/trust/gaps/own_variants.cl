fn f(n: i64) -> Result<(), String> { if n > 0 { Ok(()) } else { Err("bad".to_string()) } }
fn main() { let r = f(1).map_err(|e| e.len()); println!("{}", r.is_ok()); let o = f(1).ok(); println!("{}", o.is_some()); }
