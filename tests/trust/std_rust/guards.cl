use std::collections::HashMap; use std::sync::RwLock;
fn main() { let rw = RwLock::new(HashMap::new()); rw.write().unwrap().insert("k".to_string(), 1); println!("w"); println!("{:?}", rw.read().unwrap().get("k")); println!("{:?}", rw.read().unwrap().len()); }
