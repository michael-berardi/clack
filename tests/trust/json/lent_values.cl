use serde_json::{json, Value};
fn doc(v: &Value, depth: usize) -> Result<(), String> { if depth > 4 { return Err("deep".into()); } match v { Value::Object(object) => { for (key, nested) in object { if key == "bad" { return Err(format!("bad at {}", depth)); } doc(nested, depth + 1)?; } Ok(()) } Value::Array(all) => { for one in all { doc(one, depth + 1)?; } Ok(()) } _ => Ok(()) } }
fn args(v: &Value) -> Result<usize, String> { let mut n = 0; if let Some(o) = v.as_object() { for (key, value) in o { if key == "args" { if let Some(args) = value.as_array().and_then(|a| a.iter().map(|v| v.as_str().map(str::to_string)).collect::<Option<Vec<_>>>()) { n += args.len(); } } else { doc(value, 1)?; } } } Ok(n) }
fn linked(l: &[Value], k: &str) -> Vec<Value> { l.iter().filter(|v| v["k"] == k).cloned().collect() }
fn refs<'a>(l: &'a [Value], k: &str) -> Vec<&'a Value> { l.iter().filter(|v| v["k"] == k).collect() }
fn main() { println!("{:?} {:?}", doc(&json!({"a": [{"bad": 1}]}), 0), doc(&json!({"a": [1]}), 0)); println!("{:?} {:?}", args(&json!({"args": ["x", "y"], "z": {}})), args(&json!({"args": [1], "z": {"bad": 0}})));
 let r = json!({"title": "t", "k": "a"}); let l = json!({"p": [{"k": "a", "title": "t", "body": 1}, {"k": "b"}]}); let list = l["p"].as_array().ok_or("no").unwrap(); let m = refs(list, "a"); if let Some(p) = m.first() { println!("{} {}", p["title"] != r["title"], p["body"] != r["body"]); println!("{}", p["title"].as_str().unwrap_or("")); }
 let m = linked(list, "b"); if let Some(p) = m.first() { println!("{}", p["title"] == r["title"]); } }
