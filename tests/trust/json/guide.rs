use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
#[derive(Debug, Serialize, Deserialize)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
struct Account {
    user_id: u32,
    #[serde(default)] tags: Vec<String>,
    #[serde(skip_serializing_if = "Option::is_none")] plan: Option<Plan>,
}
#[derive(Debug, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "lowercase")]
enum Plan { Free, Paid { until: String } }
fn load(text: &str) -> Result<Account, serde_json::Error> { serde_json::from_str(text) }
fn all() -> Result<(), serde_json::Error> {
    let v = json!({ "userId": 7, "plan": { "kind": "free" } });
    println!("{:?} {}", v["plan"]["kind"].as_str(), v["no"]["such"]);
    let account: Account = serde_json::from_value(v)?;
    println!("{}", serde_json::to_string_pretty(&account)?);
    Ok(())
}
fn main() { all().unwrap(); println!("{}", load("{}").is_err()); let n: Value = json!(null); println!("{}", n); }
