// CL4003
use serde_json::{json, Value};
fn eat(v: Value) -> bool { v.is_null() }
fn main() { let v = json!({"a": 1}); println!("{}", eat(v)); println!("{}", v["a"]); }
