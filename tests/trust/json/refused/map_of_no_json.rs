// CL3003
use std::collections::HashMap;
struct N { t: i32 }
fn main() { let mut b: HashMap<String, N> = HashMap::new(); b.insert("a".to_string(), N { t: 1 }); println!("{}", serde_json::to_string(&b).unwrap()); }
