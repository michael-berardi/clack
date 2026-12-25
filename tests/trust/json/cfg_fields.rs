use serde::{Deserialize, Serialize};
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
struct Settings {
    first_name: String,
    #[cfg(any(unix, windows))]
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    known_paths: Vec<String>,
    #[cfg(target_os = "plan9")]
    never_there: NoSuchType,
    #[cfg_attr(all(), serde(rename = "kind"))]
    r#type: Option<Kind>,
}
#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
enum Kind {
    PlainOne,
    #[cfg(target_os = "plan9")]
    Never(NoSuchType),
    #[cfg(not(target_os = "plan9"))]
    WithNumber(i64),
}
#[derive(Debug, Serialize, Deserialize)]
struct Nothing;
fn main() {
    let s: Settings = serde_json::from_str(r#"{"firstName":"a","kind":{"with_number":3}}"#).unwrap();
    println!("{:?}", s);
    println!("{}", serde_json::to_string(&s).unwrap());
    let t: Result<Settings, _> = serde_json::from_str(r#"{"firstName":"a","neverThere":1}"#);
    println!("{}", t.unwrap_err());
    println!("{} {}", serde_json::to_string(&Nothing).unwrap(), serde_json::to_string(&Kind::PlainOne).unwrap());
    println!("{}", serde_json::from_slice::<Kind>(b"\"plain_one\"").is_ok());
}
