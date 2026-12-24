use serde_json::{json, Value}; use std::collections::HashSet;
fn main() { let r = json!({"a": 1}); for p in r.as_object().into_iter().flat_map(|all| all.values()) { println!("{p}"); } let s: HashSet<String> = HashSet::new(); println!("{}", s.contains("a")); }
