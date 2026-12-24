use serde_json::json; const BAD: [&str; 2] = ["key", "token"]; fn norm(s: &str) -> String { s.to_lowercase() }
fn main() { let r = json!({"b": 1, "a": 2}); for (name, _) in r.as_object().unwrap() { assert!(!BAD.contains(&norm(name).as_str()), "{name}"); println!("{name}"); } for (name, v) in r.as_object().unwrap() { assert_eq!(name.len(), 1, "{name}"); println!("{name} {v}"); } }
