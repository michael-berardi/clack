// Errors of one's own in serde, both ways, with the place in the text that serde_json gives them.
use serde::de::{self, Error as _};
use serde::ser::Error as SerError;
use serde::{Deserialize, Deserializer, Serialize, Serializer};
#[derive(Debug, PartialEq)] struct Id { n: u32 }
impl<'de> Deserialize<'de> for Id {
    fn deserialize<D: Deserializer<'de>>(d: D) -> Result<Self, D::Error> {
        let text = String::deserialize(d)?;
        match text.parse::<u32>() { Ok(n) => Ok(Id { n: n }), Err(e) => Err(serde::de::Error::custom(e)) }
    }
}
impl Serialize for Id {
    fn serialize<S: Serializer>(&self, s: S) -> Result<S::Ok, S::Error> {
        if self.n == 13 { return Err(S::Error::custom("thirteen is unlucky")); }
        if self.n == 14 { return Err(serde::ser::Error::custom(format!("{} is worse", self.n))); }
        if self.n == 15 { return Err(SerError::custom('x')); }
        s.serialize_str(&self.n.to_string())
    }
}
fn even<'de, D>(d: D) -> Result<u32, D::Error> where D: Deserializer<'de> {
    let n = u32::deserialize(d)?;
    if n % 2 == 1 { return Err(D::Error::custom(format!("{n} is odd"))); }
    if n == 8 { return Err(<D::Error as de::Error>::custom("eight")); }
    if n == 10 { return Err(de::Error::missing_field("ten")); }
    if n == 12 { return Err(de::Error::unknown_variant("twelve", &["a", "b", "c"])); }
    if n == 14 { return Err(de::Error::unknown_field("f", &["a", "b"])); }
    Ok(n)
}
fn small<'de, D: Deserializer<'de>>(d: D) -> Result<Option<u8>, D::Error> {
    let t: Option<String> = Option::deserialize(d)?;
    t.map(|t| t.parse::<u8>().map_err(de::Error::custom)).transpose()
}
fn refuse<E: de::Error>(why: &str) -> E { E::custom(why) }
struct Never;
impl<'de> Deserialize<'de> for Never { fn deserialize<D: Deserializer<'de>>(d: D) -> Result<Self, D::Error> { let _ = bool::deserialize(d)?; Err(refuse("never")) } }
#[derive(Serialize, Deserialize, Debug)] struct Row { id: Id, #[serde(deserialize_with = "even")] n: u32, #[serde(default, deserialize_with = "small")] s: Option<u8> }
fn read(t: &str) { match serde_json::from_str::<Row>(t) { Ok(r) => println!("{:?}", r), Err(e) => println!("{} | {} {} {}", e, e.line(), e.column(), e.is_data()) } }
fn main() {
    read(r#"{"id":"7","n":4,"s":"9"}"#); read(r#"{"id":"x","n":4}"#); read(r#"{"id":7,"n":4}"#); read(r#"{"id":"7","n":5}"#);
    read("{\"id\":\"7\",\n \"n\": 8 }"); read(r#"{"id":"7","n":10}"#); read(r#"{"id":"7","n":12}"#); read(r#"{"id":"7","n":14}"#); read(r#"{"id":"7","n":4,"s":"900"}"#); read(r#"{"id":"7","n":4,"s":null}"#); read(r#"{"id":"7","n":"4"}"#);
    println!("{}", serde_json::from_str::<Vec<Id>>("[\"1\", \"b\", \"3\"]").unwrap_err());
    println!("{}", serde_json::from_str::<Never>("true").map(|_| 1).unwrap_err()); println!("{}", serde_json::from_str::<Never>("1").map(|_| 1).unwrap_err());
    println!("{}", serde_json::from_value::<Row>(serde_json::json!({"id": "q", "n": 4})).unwrap_err());
    for n in [12, 13, 14, 15] { match serde_json::to_string(&Id { n: n }) { Ok(s) => println!("{}", s), Err(e) => println!("bad: {} {}", e, e.line()) } }
    println!("{:?}", serde_json::to_string(&vec![Id { n: 1 }, Id { n: 13 }, Id { n: 14 }]).map_err(|e| e.to_string()));
    println!("{:?}", serde_json::to_string_pretty(&Row { id: Id { n: 13 }, n: 1, s: None }).map_err(|e| e.to_string()));
    println!("{:?}", serde_json::to_value(&Id { n: 13 }).map_err(|e| e.to_string())); println!("{:?}", serde_json::to_vec(&Id { n: 1 }).unwrap());
}
