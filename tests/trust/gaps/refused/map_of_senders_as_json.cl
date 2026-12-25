// CL3003
use serde::Serialize; use std::collections::HashMap; use tokio::sync::oneshot; fn main() { let m: HashMap<u64, oneshot::Sender<()>> = HashMap::new(); println!("{}", serde_json::to_string(&m).unwrap()); }
