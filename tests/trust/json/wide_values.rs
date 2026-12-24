use serde::Serialize; use std::collections::BTreeMap;
#[derive(Serialize)] struct P { a: u128, b: Vec<i128> }
fn main() {
  println!("{:?}", serde_json::to_value(u128::MAX).map_err(|e| e.to_string())); println!("{:?}", serde_json::to_value(i128::MIN).map_err(|e| e.to_string()));
  println!("{:?}", serde_json::to_value(1i128 << 63).map_err(|e| e.to_string())); println!("{:?}", serde_json::to_value(-5i128).map_err(|e| e.to_string()));
  println!("{:?}", serde_json::to_value(P { a: 1 << 64, b: vec![] }).map_err(|e| e.to_string())); println!("{:?}", serde_json::to_value(P { a: 1, b: vec![-1 << 63, 1 << 80] }).map_err(|e| e.to_string()));
  println!("{:?}", serde_json::to_value(P { a: 1, b: vec![-1 << 63, 3] }).map_err(|e| e.to_string()));
  let mut m: BTreeMap<u128, i128> = BTreeMap::new(); m.insert(u128::MAX, -1); m.insert(3, i128::MIN); let t = serde_json::to_string(&m).unwrap(); println!("{}", t);
  let n: BTreeMap<u128, i128> = serde_json::from_str(&t).unwrap(); println!("{}", n == m);
  let k: u128 = 9; println!("{}", serde_json::json!({ "k": k }));
  println!("{}", serde_json::to_string(&5u128).unwrap()); let r: &'static u64 = &7u64; println!("{} {:?}", r, Some(&5i128));
}
