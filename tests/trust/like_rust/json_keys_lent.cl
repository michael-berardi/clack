use serde_json::json;
fn main() { let value = json!({"b": 1, "a": 2}); assert_eq!(value.as_object().unwrap().keys().map(String::as_str).collect::<Vec<_>>(), ["a", "b"]);
 let mut keys: Vec<&str> = value.as_object().unwrap().keys().map(String::as_str).collect(); keys.sort_unstable(); assert_eq!(keys, ["a", "b"]); println!("{:?}", keys); let t = &value["a"]; println!("{t}"); }
