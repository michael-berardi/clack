enum E { Bad }
fn f(n: i64) -> Result<(), E> { if n > 0 { return Err(E::Bad); } Ok(()) }
fn a(n: i64) -> Result<(), i64> { f(n).map_err(|_| 3) }
fn b(n: i64) -> Option<()> { f(n).ok() }
fn c(n: i64) -> Option<()> { match f(n) { Ok(v) => Some(v), Err(_) => None } }
fn d(n: i64) -> Result<(), i64> { let r = f(n).map_err(|_| 3); r }
fn main() { println!("{} {} {} {}", a(0).is_ok(), b(0).is_some(), c(0).is_some(), d(1).is_ok()); f(1).ok(); let _ = f(1).map_err(|_| 5); let k = f(0).ok(); if k.is_some() { println!("k"); } }
