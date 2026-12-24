// CL6001
use serde::Deserialize;
#[derive(Deserialize)]
struct A<'a> { a: &'a str }
fn main() { let a: A = serde_json::from_str("{\"a\":\"x\"}").unwrap(); println!("{}", a.a); }
