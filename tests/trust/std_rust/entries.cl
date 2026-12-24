use std::collections::HashMap;
fn main() { let mut m: HashMap<String, Vec<i64>> = HashMap::new(); m.entry("a".to_string()).or_insert_with(Vec::new).push(2); println!("{:?}", m);
 let mut n: HashMap<i64, String> = HashMap::new(); n.entry(1).or_insert_with(String::new).push_str("x"); println!("{:?}", n); }
