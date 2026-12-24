use serde_json::{json, Value};
fn main() { let mut s = json!({"profiles": [{"id": "a", "args": [1]}, {"id": "b", "args": [2]}]});
 s["profiles"].as_array_mut().unwrap().iter_mut().find(|p| p["id"] == "b").unwrap()["args"] = json!(["--model", "x"]); println!("{}", s);
 if let Some(p) = s["profiles"].as_array_mut().unwrap().iter_mut().find(|p| p["id"] == "a") { p["args"] = json!(null); } println!("{}", s); let _: &Value = &s; }
