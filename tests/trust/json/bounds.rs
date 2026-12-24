use serde::{de::DeserializeOwned, Deserialize, Serialize};
use serde_json::{json, Value};
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
struct Row { id: u32, name: String }
#[derive(Clone, Debug, Serialize, Deserialize)]
struct Page<T> { items: Vec<T>, next: Option<String> }
fn load<T: DeserializeOwned>(text: &str) -> Result<T, String> {
    match serde_json::from_str::<T>(text) { Ok(v) => Ok(v), Err(e) => Err(e.to_string()) }
}
fn show<T: Serialize>(x: &T) -> String { serde_json::to_string(x).unwrap() }
fn value<T>(x: T) -> Value where T: Serialize { serde_json::to_value(x).unwrap() }
fn main() {
    let r: Row = load("{\"id\":1,\"name\":\"n\"}").unwrap();
    println!("{:?} {}", r, show(&r));
    println!("{:?}", load::<Row>("{\"id\":1}"));
    let p = load::<Page<Row>>("{\"items\":[{\"id\":2,\"name\":\"z\"}],\"next\":null}").unwrap();
    println!("{} {}", show(&p), p.items.len());
    println!("{}", value(vec![1, 2]));
    println!("{}", value(r.clone())["name"]);
    let v = json!({"a": [1, {"b": r}], "c": null});
    println!("{} {}", show(&v), v["a"][1]["b"]["id"]);
    println!("{:?} {:?}", v.get("a").is_some(), v["a"].get(0));
}
