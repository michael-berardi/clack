use serde::{Deserialize, Serialize};
use serde_json::{json, Map, Value};
#[derive(Debug, Serialize, Deserialize)]
#[serde(tag = "k")]
enum In { A { x: i32 }, B }
#[derive(Debug, Serialize, Deserialize)]
#[serde(untagged)]
enum Un { A(i32), B(bool) }
#[derive(Debug, Serialize, Deserialize)]
struct Out { a: In, #[serde(default)] b: Vec<Un> }
#[derive(Clone, Debug, Serialize, Deserialize, PartialEq)]
struct Node { name: String, #[serde(default, skip_serializing_if = "Vec::is_empty")] children: Vec<Node> }
#[derive(Clone, Debug, Serialize)]
#[serde(rename_all = "camelCase")]
struct Out2 { first_name: String, value: Value, extra: Map<String, Value>, #[serde(skip_serializing)] hidden: i32, #[serde(skip_serializing_if = "is_zero")] zero: i64, #[serde(skip_serializing_if = "Value::is_null")] nul: Value }
fn is_zero(n: &i64) -> bool { *n == 0 }
fn out(s: &str) {
    match serde_json::from_str::<Out>(s) { Ok(v) => println!("{}", serde_json::to_string(&v).unwrap()), Err(e) => println!("{} => {}", s, e) }
}
fn describe(v: &Value) -> String {
    match v {
        Value::Null => "null".to_string(),
        Value::Bool(b) => format!("bool {}", b),
        Value::Number(n) => format!("number {}", n),
        Value::String(s) => format!("string {}", s),
        Value::Array(a) => format!("array {}", a.len()),
        Value::Object(o) => format!("object {}", o.len()),
    }
}
fn load(s: &str) -> Result<Value, serde_json::Error> {
    let v: Value = serde_json::from_str(s)?;
    Ok(v)
}
fn name_of(v: &Value) -> Option<&str> { v.get("name")?.as_str() }
fn main() {
    out("{\"a\":{\"k\":\"A\",\"x\":1},\"b\":[1,true]}");
    out("{\"a\":{\"k\":\"A\"},\"b\":[1,true]}");
    out("{\"a\":{\"k\":\"A\"} }");
    out("{\"a\":{\"k\":\"C\"} }");
    out("{\"a\":{\"k\":\"B\"},\"b\":[1,\"x\" ]}");
    out("{\"a\":{\"k\":\"B\"},\"b\":[1,\"x\" , 5]}");
    let n: Node = serde_json::from_str("{\"name\":\"a\",\"children\":[{\"name\":\"b\",\"children\":[{\"name\":\"c\"}]},{\"name\":\"d\"}]}").unwrap();
    println!("{}", serde_json::to_string(&n).unwrap());
    let mut v = load("{\"name\":\"n\",\"list\":[1,2,3],\"deep\":{\"a\":{\"b\":[10,20]}}}").unwrap();
    println!("{:?}", name_of(&v));
    for x in v["list"].as_array().unwrap() { println!("{}", describe(x)); }
    println!("{} {}", describe(&v), describe(&v["name"]));
    v["name"] = json!("m");
    v["new"] = json!({ "z": 1 });
    v["new"]["y"] = json!([true]);
    v["deep"]["a"]["b"][1] = json!("changed");
    println!("{}", v);
    if let Some(list) = v["list"].as_array_mut() { list.push(json!(4)); }
    if let Some(o) = v.as_object_mut() { o.insert("inserted".to_string(), Value::Bool(false)); o.remove("new"); }
    if let Some(o) = v.get_mut("deep") { o["more"] = json!(null); }
    println!("{}", v);
    println!("{:?} {:?}", v.pointer("/deep/a/b/1"), v.pointer("/deep/x"));
    let t = v["list"].take();
    println!("{} {}", t, v["list"]);
    if let Some(o) = v.as_object() {
        for (k, x) in o { println!("{} = {}", k, x); }
        println!("{}", o.contains_key("name"));
    }
    println!("{:?} {:?}", v.get("name"), v["deep"].get("nothing"));
    println!("{}", t.get(1).unwrap());
    println!("{}", t[1].as_f64().unwrap());
    let mut m = Map::new();
    m.insert("b".to_string(), json!(1)); m.insert("a".to_string(), json!(2));
    let whole = Value::Object(m.clone());
    println!("{}", whole);
    let o2 = Out2 { first_name: "f".to_string(), value: whole, extra: m, hidden: 1, zero: 0, nul: Value::Null };
    println!("{}", serde_json::to_string(&o2).unwrap());
    let s = Value::String("text".to_string());
    println!("{} {} {}", s, s.is_string(), s.as_str().unwrap());
    let list: Vec<Value> = vec![json!(1), json!("x")];
    println!("{}", Value::Array(list.clone()));
    println!("{}", json!(list));
    println!("{}", json!({ "o": o2.first_name, "n": n, "i": 3u8, "f": 0.5, "opt": Some(1), "nested": json!({"a": 1}) }));
    assert_eq!(json!({"a": [1, 2]}), json!({"a": [1, 2]}));
    assert_eq!(v["name"], "m");
    println!("{:#}", json!({"a": [1, 2]}));
    match load("[1,") { Ok(_) => {} Err(e) => println!("{} {:?}", e, e.is_eof()) }
}
