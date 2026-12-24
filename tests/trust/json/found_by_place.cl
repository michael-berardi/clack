use serde_json::{json, Value};
#[derive(Debug, Clone, PartialEq)] struct Identity { pid: u32, started: Option<(u64, u64)> }
fn main() { let verdict = json!({"alive": [[4, [1, 2]], [5], ["x"], [6, [1]]]});
 let listed: Vec<Identity> = verdict["alive"].as_array().map(|entries| { entries.iter().filter_map(|entry| { let pid = entry.get(0)?.as_u64()? as u32; let started = entry.get(1).and_then(|pair| pair.as_array()).and_then(|pair| { Some((pair.first()?.as_u64()?, pair.get(1)?.as_u64()?)) }); Some(Identity { pid, started }) }).collect() }).unwrap_or_default(); println!("{:?}", listed); }
