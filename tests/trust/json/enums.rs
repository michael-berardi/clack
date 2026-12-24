use serde::{Deserialize, Serialize};
use serde_json::{json, Map, Value};

#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(tag = "type", rename_all = "kebab-case")]
enum Event { Started, OutputLine { text: String, at: u64 }, Closed(Reason), #[serde(rename = "gone!")] Gone }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
struct Reason { code: i32, #[serde(alias = "msg", alias = "text")] message: Option<String> }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(tag = "t", content = "c")]
enum Adjacent { Unit, One(String), Two(i32, i32), Fields { a: bool } }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(untagged)]
enum Either { Num(i64), Text(String), Pair(i64, i64), Named { x: f64 }, Nothing }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
struct Meters(f64);
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
struct Point(i32, i32);
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
struct Marker;
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(transparent)]
struct Wrapped { inner: Vec<Meters> }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
struct Base { id: u32, name: String }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
struct Extended { #[serde(flatten)] base: Base, own: bool, #[serde(flatten)] more: Map<String, Value> }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "SCREAMING_SNAKE_CASE")]
enum Level { VeryLow, High, #[serde(other)] Unknown }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize, Default)]
#[serde(default, rename_all = "PascalCase")]
struct Settings { font_size: u16, theme: String, #[serde(skip)] cached: i32, deep: Inner, list: Vec<i32>, on: Option<bool> }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize, Default)]
struct Inner { a: i32, #[serde(default = "five")] b: String }
fn five() -> String { "five".to_string() }

fn event(s: &str) {
    match serde_json::from_str::<Event>(s) { Ok(v) => println!("{:?} {}", v, serde_json::to_string(&v).unwrap()), Err(e) => println!("{} => {}", s, e) }
}
fn adjacent(s: &str) {
    match serde_json::from_str::<Adjacent>(s) { Ok(v) => println!("{:?} {}", v, serde_json::to_string(&v).unwrap()), Err(e) => println!("{} => {}", s, e) }
}
fn either(s: &str) {
    match serde_json::from_str::<Either>(s) { Ok(v) => println!("{:?} {}", v, serde_json::to_string(&v).unwrap()), Err(e) => println!("{} => {}", s, e) }
}
fn level(s: &str) {
    match serde_json::from_str::<Vec<Level>>(s) { Ok(v) => println!("{:?} {}", v, serde_json::to_string(&v).unwrap()), Err(e) => println!("{} => {}", s, e) }
}
fn settings(s: &str) {
    match serde_json::from_str::<Settings>(s) { Ok(v) => println!("{:?} {}", v, serde_json::to_string(&v).unwrap()), Err(e) => println!("{} => {}", s, e) }
}
fn extended(s: &str) {
    match serde_json::from_str::<Extended>(s) { Ok(v) => println!("{} {}", serde_json::to_string(&v).unwrap(), serde_json::to_string_pretty(&v).unwrap()), Err(e) => println!("{} => {}", s, e) }
}
fn main() {
    event("{\"type\":\"started\"}");
    event("{\"at\":3,\"type\":\"output-line\",\"text\":\"hi\"}");
    event("{\"type\":\"closed\",\"code\":-1,\"msg\":\"bye\"}");
    event("{\"type\":\"gone!\",\"x\":[1,2]}");
    event("{\"type\":\"nope\"}");
    event("{\"text\":\"hi\"}");
    event("{\"type\":\"output-line\",\"text\":\"hi\"}");
    event("5");
    adjacent("{\"t\":\"Unit\"}"); adjacent("{\"t\":\"One\",\"c\":\"x\"}"); adjacent("{\"c\":[1,2],\"t\":\"Two\"}"); adjacent("{\"t\":\"Fields\",\"c\":{\"a\":true}}");
    adjacent("{\"t\":\"One\"}"); adjacent("{\"c\":1}");
    either("5"); either("\"t\""); either("[1,2]"); either("{\"x\":1}"); either("null"); either("true");
    level("[\"VERY_LOW\",\"HIGH\",\"what\"]");
    settings("{}"); settings("{\"FontSize\":3,\"Deep\":{\"a\":1,\"b\":\"\"},\"List\":[1],\"On\":false}"); settings("{\"Deep\":{}}");
    extended("{\"id\":1,\"name\":\"n\",\"own\":true,\"z\":{\"q\":[]},\"b\":2}"); extended("{\"id\":1,\"own\":true}");
    let w = Wrapped { inner: vec![Meters(1.5), Meters(2.0)] };
    println!("{}", serde_json::to_string(&w).unwrap());
    let w2: Wrapped = serde_json::from_str("[3,4.5]").unwrap();
    println!("{:?}", w2);
    let t = (Point(1, 2), Marker, 'x', Some("s".to_string()), ());
    println!("{}", serde_json::to_string(&t).unwrap());
    let p: Point = serde_json::from_str("[4,5]").unwrap();
    println!("{:?}", p);
    match serde_json::from_str::<Point>("[4]") { Ok(_) => {} Err(e) => println!("{}", e) }
    match serde_json::from_str::<Point>("[4,5,6]") { Ok(_) => {} Err(e) => println!("{}", e) }
    match serde_json::from_str::<(i32, bool)>("[4]") { Ok(_) => {} Err(e) => println!("{}", e) }
    match serde_json::from_str::<Vec<u8>>("[4,-1]") { Ok(_) => {} Err(e) => println!("{}", e) }
    match serde_json::from_str::<Vec<u8>>("{}") { Ok(_) => {} Err(e) => println!("{}", e) }
    match serde_json::from_str::<i32>("1.5") { Ok(_) => {} Err(e) => println!("{}", e) }
    match serde_json::from_str::<char>("\"ab\"") { Ok(_) => {} Err(e) => println!("{}", e) }
    match serde_json::from_str::<Reason>("[7,null]") { Ok(r) => println!("{:?}", r), Err(e) => println!("{}", e) }
    match serde_json::from_value::<Reason>(json!({ "code": "x" })) { Ok(r) => println!("{:?}", r), Err(e) => println!("{} {}", e, e.line()) }
    let bytes = serde_json::to_vec(&json!([1, "a"])).unwrap();
    println!("{} {}", bytes.len(), serde_json::from_slice::<Value>(&bytes).unwrap());
    let empty = json!({ "a": {}, "b": [], "c": [[]] });
    println!("{}", serde_json::to_string_pretty(&empty).unwrap());
}
