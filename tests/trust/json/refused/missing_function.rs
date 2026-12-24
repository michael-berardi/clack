// CL6001
use serde::Deserialize;
#[derive(Deserialize)]
struct A { #[serde(default = "nowhere")] a: i32 }
fn main() { let a: A = serde_json::from_str("{}").unwrap(); println!("{}", a.a); }
