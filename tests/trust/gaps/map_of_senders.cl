// A map whose values have no JSON is fine beside maps that are written as JSON: nobody asks for its own.
use serde::{Deserialize, Deserializer, Serialize, Serializer};
use std::collections::HashMap;
use tokio::sync::oneshot;
#[derive(Clone, Copy, PartialEq, Eq, Hash)]
struct Id { n: u64 }
impl Serialize for Id { fn serialize<S: Serializer>(&self, s: S) -> Result<S::Ok, S::Error> { s.serialize_str("k") } }
impl<'de> Deserialize<'de> for Id { fn deserialize<D: Deserializer<'de>>(d: D) -> Result<Self, D::Error> { let _ = String::deserialize(d)?; Ok(Id { n: 1 }) } }
fn main() {
    let (tx, _rx) = oneshot::channel::<()>();
    let mut stops: HashMap<Id, oneshot::Sender<()>> = HashMap::new();
    stops.insert(Id { n: 1 }, tx);
    let mut shown: HashMap<Id, i32> = HashMap::new();
    shown.insert(Id { n: 1 }, 2);
    println!("{} {}", stops.len(), serde_json::to_string(&shown).unwrap());
}
