// CL6001
use serde::Serialize;
struct Plain { a: i32 }
#[derive(Serialize)]
struct Holder { p: Plain }
fn main() { println!("{}", serde_json::to_string(&Holder { p: Plain { a: 1 } }).unwrap()); }
