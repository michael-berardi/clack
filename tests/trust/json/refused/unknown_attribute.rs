// CL3003
use serde::Serialize;
#[derive(Serialize)]
#[serde(rename_everything = "camelCase")]
struct A { a: i32 }
fn main() { println!("{}", serde_json::to_string(&A { a: 1 }).unwrap()); }
