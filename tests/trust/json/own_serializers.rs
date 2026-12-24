use serde::{Deserialize, Deserializer, Serialize, Serializer};
use serde_json::{json, Map, Value};
mod checkpoint {
    use serde::{Deserialize, Deserializer, Serialize, Serializer};
    pub fn serialize_up<S: Serializer>(value: &Option<String>, serializer: S) -> Result<S::Ok, S::Error> {
        match value { Some(s) => serializer.serialize_str(&s.to_uppercase()), None => serializer.serialize_none() }
    }
    pub fn deserialize_low<'de, D: Deserializer<'de>>(deserializer: D) -> Result<Option<String>, D::Error> {
        match Option::<String>::deserialize(deserializer)? { Some(s) => Ok(Some(s.to_lowercase())), None => Ok(None) }
    }
}
mod plus {
    use serde::{Deserialize, Deserializer, Serialize, Serializer};
    pub fn serialize<S>(value: &i64, serializer: S) -> Result<S::Ok, S::Error> where S: Serializer { (*value + 1).serialize(serializer) }
    pub fn deserialize<'de, D>(d: D) -> Result<i64, D::Error> where D: Deserializer<'de> { let n = i64::deserialize(d)?; Ok(n - 1) }
}
fn is_default<T: Default + PartialEq>(v: &T) -> bool { *v == T::default() }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
struct Row {
    #[serde(serialize_with = "checkpoint::serialize_up", deserialize_with = "checkpoint::deserialize_low")] the_name: Option<String>,
    #[serde(default, serialize_with = "checkpoint::serialize_up", deserialize_with = "checkpoint::deserialize_low")] other: Option<String>,
    #[serde(with = "plus")] n: i64,
    #[serde(default, skip_serializing_if = "is_default")] zero: i32,
    #[serde(default, skip_serializing_if = "is_default")] word: String,
}
struct Usage { extra: Option<String>, provider: i32, list: Vec<Row> }
impl Serialize for Usage {
    fn serialize<S: serde::Serializer>(&self, serializer: S) -> Result<S::Ok, S::Error> {
        use serde::ser::SerializeStruct;
        let mut row = serializer.serialize_struct("Usage", 3)?;
        match &self.extra {
            Some(id) => row.serialize_field("provider", id)?,
            None => row.serialize_field("provider", &self.provider)?,
        }
        row.serialize_field("list", &self.list)?;
        row.serialize_field("null", &self.extra)?;
        row.end()
    }
}
#[derive(Clone, Debug, Serialize, Deserialize)]
struct Wire { version: u32, all: Vec<i64> }
#[derive(Clone, Debug)]
struct File { version: u32, sum: i64 }
impl Serialize for File {
    fn serialize<S>(&self, serializer: S) -> Result<S::Ok, S::Error> where S: Serializer { Wire { version: self.version, all: vec![self.sum, 0] }.serialize(serializer) }
}
impl<'de> Deserialize<'de> for File {
    fn deserialize<D>(deserializer: D) -> Result<Self, D::Error> where D: Deserializer<'de> {
        let wire = Wire::deserialize(deserializer)?;
        let mut sum = 0;
        for n in &wire.all { sum += n; }
        Ok(File { version: wire.version, sum })
    }
}
#[derive(Debug, Serialize, Deserialize)]
struct Outer { f: File, more: Vec<File>, opt: Option<File> }
fn row(s: &str) { match serde_json::from_str::<Row>(s) { Ok(r) => println!("{:?} {}", r, serde_json::to_string(&r).unwrap()), Err(e) => println!("{} => {}", s, e) } }
fn outer(s: &str) { match serde_json::from_str::<Outer>(s) { Ok(r) => println!("{:?} {}", r, serde_json::to_string_pretty(&r).unwrap()), Err(e) => println!("{} => {} {}", s, e, e.line()) } }
fn extra(row: &impl Serialize) -> Value { serde_json::to_value(row).unwrap() }
fn main() {
    row("{\"theName\":\"ABC\",\"n\":5}");
    row("{\"theName\":null,\"other\":\"X\",\"n\":5,\"zero\":3,\"word\":\"w\"}");
    row("{\"n\":5}");
    row("{\"theName\":7,\"n\":5}");
    row("{\"theName\":\"a\",\"n\":\"x\"}");
    let r: Row = serde_json::from_value(json!({"theName": "q", "n": 1})).unwrap();
    let u = Usage { extra: None, provider: 4, list: vec![r.clone()] };
    println!("{}", serde_json::to_string(&u).unwrap());
    let u = Usage { extra: Some("e".to_string()), provider: 4, list: vec![] };
    println!("{}", extra(&u));
    println!("{}", json!({ "u": u, "r": r }));
    outer("{\"f\":{\"version\":1,\"all\":[1,2]},\"more\":[{\"version\":2,\"all\":[]}],\"opt\":null}");
    outer("{\"f\":{\"version\":1,\"all\":[1,2]},\"more\":[],\"opt\":{\"version\":2,\"all\":[9]}}");
    outer("{\"f\":{\"version\":1,\n\"all\":[1,true]},\"more\":[]}");
    outer("{\"f\":{\"version\":1},\"more\":[]}");
}
