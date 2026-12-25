use serde::{Deserialize, Serialize};
use serde_json::{json, Map, Value};
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize, Default)]
#[serde(rename_all = "camelCase", deny_unknown_fields, default)]
struct Row { row_id: u32, names: Vec<String>, at: Option<i64> }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize, Default)]
#[serde(rename_all = "lowercase")]
enum Kind { #[default] Plain, Fancy }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize, Default)]
struct Holder { #[serde(default)] kind: Kind, #[serde(default)] row: Row, #[serde(default)] own: Own }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
struct Own { size: i32 }
impl Default for Own { fn default() -> Self { Own { size: 12 } } }
fn then<T, U, F: Fn(T) -> Option<U>>(o: Option<T>, f: F) -> Option<U> { match o { Some(x) => f(x), None => None } }
fn boxed(s: &str) -> Result<Row, Box<dyn std::error::Error>> { let r: Row = serde_json::from_str(s)?; Ok(r) }
fn text(s: &str) -> Result<Row, String> { match serde_json::from_str(s) { Ok(r) => Ok(r), Err(error) => Err(format!("bad: {error}")) } }
fn main() {
    let v = json!({"rowId": 3, "names": ["z", "a"], "at": null, "s": "t", "n": 4, "f": 1.5, "b": true, "l": [1, "x", 3]});
    println!("{:?}", then(v.get("s"), Value::as_str));
    println!("{:?}", then(v.get("n"), Value::as_u64).unwrap_or(0));
    println!("{}", v["s"].as_str().unwrap_or("none"));
    println!("{}", v["zz"].as_str().unwrap_or("none"));
    println!("{}", v["l"].as_array().unwrap().len());
    println!("{} {}", v.pointer("/names/1").is_some(), v.pointer("/names/9").is_none());
    let r: Result<Row, serde_json::Error> = serde_json::from_value(v.clone());
    println!("{}", r.is_err());
    let r: Row = serde_json::from_value(json!({"rowId": 3, "names": ["z"], "at": null})).unwrap();
    println!("{:?} {}", r, serde_json::to_value(&r).unwrap());
    println!("{}", serde_json::to_vec_pretty(&r).unwrap().len());
    println!("{:?}", serde_json::from_str::<Row>("{").is_err());
    match boxed("{\"rowId\":true}") { Ok(r) => println!("{:?}", r), Err(e) => println!("boxed {}", e) }
    println!("{:?}", text("[1,"));
    let h: Holder = serde_json::from_str("{}").unwrap();
    println!("{:?} {}", h, serde_json::to_string(&h).unwrap());
    let h: Holder = serde_json::from_str("{\"kind\":\"fancy\",\"own\":{\"size\":1}}").unwrap();
    println!("{:?} {}", h, h == Holder::default());
    let mut words: Vec<String> = Vec::new();
    for x in v["l"].as_array().unwrap() { if let Some(s) = x.as_str() { words.push(s.to_string()); } }
    println!("{:?}", words);
    let mut o = v.clone();
    if let Some(m) = o.as_object_mut() { m.remove("names"); m.insert("new".into(), Value::Bool(false)); }
    o.as_object_mut().unwrap().remove("l");
    println!("{}", o);
    if let Some(l) = o.get_mut("s") { *l = Value::from("changed"); }
    println!("{}", o["s"]);
    let x: Value = 5.into();
    let y: Value = "y".into();
    println!("{} {} {}", x, y, Value::from(vec![1, 2]));
    let mut m = Map::new();
    m.insert("k".to_string(), json!(1));
    m.insert("a".into(), Value::Null);
    println!("{}", Value::Object(m));
    if let Some(items) = o.get_mut("nope") { *items = json!(1); } else { println!("none"); }
    let taken = o["s"].take();
    println!("{} {}", taken, o);
    let mut list = json!([]);
    if let Some(a) = list.as_array_mut() { a.push(json!({"a": 1})); a.push(json!(2)); }
    println!("{} {}", list, list[0]["a"]);
}
