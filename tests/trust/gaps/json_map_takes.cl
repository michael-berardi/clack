use serde_json::{json, Map, Value};
fn f(mut v: Value) -> Result<Value, String> { let map = v.as_object_mut().ok_or("x")?; if let Some(value) = map.remove("t") { println!("{}", value); let text = value.as_str().ok_or("y")?; map.insert("b".into(), json!(text.len())); } Ok(v) }
fn put(m: &mut Map<String, Value>, k: &str) -> Option<Value> { m.insert(k.to_string(), json!({"n": [1, "x"]})) }
fn gone(mut m: Map<String, Value>, keys: &[&str]) -> Vec<Value> { let mut out = Vec::new(); for k in keys { if m.remove(*k).is_some() { println!("{} was there", k); } match m.remove(&k.to_string()) { Some(v) => out.push(v), None => {} } } println!("{} left", m.len()); out }
fn main() {
    println!("{}", f(json!({"t": "hi", "u": 1})).unwrap());
    let mut m = Map::new(); println!("{:?}", put(&mut m, "a")); println!("{:?}", put(&mut m, "a").map(|v| v["n"][1].clone())); m.insert("b".to_string(), Value::from("s")); 
    if let Some(Value::String(s)) = m.remove("b") { println!("{s}"); }
    let taken = m.remove("a").and_then(|v| v.get("n").cloned()).unwrap_or(Value::Null); println!("{} {}", taken, m.is_empty());
    m.insert("c".into(), taken); let n = m.remove("none").is_none(); println!("{n} {:?}", gone(m, &["c", "d"]));
}
