use serde::{Deserialize, Deserializer, Serialize, Serializer};
use serde::ser::SerializeMap;
use serde_json::{json, Value};
#[derive(Clone, Debug)]
struct Pairs<V> { all: Vec<(String, V)> }
impl<V: Serialize> Serialize for Pairs<V> {
    fn serialize<S: Serializer>(&self, s: S) -> Result<S::Ok, S::Error> {
        let mut m = s.serialize_map(Some(self.all.len()))?;
        for (k, v) in &self.all { m.serialize_entry(k, v)?; }
        m.end()
    }
}
impl<'de, V: Deserialize<'de>> Deserialize<'de> for Pairs<V> {
    fn deserialize<D: Deserializer<'de>>(d: D) -> Result<Self, D::Error> {
        let all = Vec::<(String, V)>::deserialize(d)?;
        Ok(Pairs { all })
    }
}
#[derive(Clone, Debug, Serialize, Deserialize)]
struct Doc { a: Pairs<i32>, b: Option<Pairs<Vec<String>>> }
fn main() {
    let d: Doc = serde_json::from_str("{\"a\":[[\"x\",1],[\"y\",2]],\"b\":[[\"q\",[\"w\"]]]}").unwrap();
    println!("{} {:?}", serde_json::to_string(&d).unwrap(), d);
    println!("{}", json!({ "d": d, "p": Pairs { all: vec![("k".to_string(), Value::Null)] } }));
    match serde_json::from_str::<Doc>("{\"a\":[[\"x\",true]]}") { Ok(_) => println!("?"), Err(e) => println!("{}", e) }
}
