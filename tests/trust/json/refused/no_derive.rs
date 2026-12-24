// CL3003
use serde::Serialize;
struct Plain { a: i32 }
#[derive(Serialize)]
struct Holder { p: Plain }
fn show<T: Serialize>(x: &T) -> String { serde_json::to_string(x).unwrap() }
fn main() { println!("{}", show(&Plain { a: 1 })); }
