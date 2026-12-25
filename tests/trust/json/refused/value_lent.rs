// CL4004
use serde_json::{json, Value};
fn main() { let mut v = json!({"a": [1]}); let a: &Value = &v["a"]; v["b"] = json!(2); println!("{}", a); }
