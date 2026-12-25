use serde_json::{json, Value}; use std::collections::{HashMap, BTreeMap};
fn go(root: &mut Value, id: &str) -> Result<i64, String> {
    let providers = root.as_object_mut().ok_or("must be an object")?.entry("providers").or_insert_with(|| json!({})).as_object_mut().ok_or("inner")?;
    let go = providers.entry(id).or_insert_with(|| json!({})).as_object_mut().ok_or("go")?;
    go.entry("url").or_insert_with(|| json!("https")); go.entry("models").or_insert_with(|| json!([])).as_array_mut().ok_or("list")?.push(json!({"id": 1}));
    Ok(go.len() as i64)
}
fn main() { let mut h: HashMap<String, Vec<i32>> = HashMap::new(); h.entry("a".into()).or_insert_with(|| vec![1]).push(2); let mut b: BTreeMap<i32, i32> = BTreeMap::new(); *b.entry(1).or_insert_with(|| 4) += 1; println!("{:?} {:?}", h, b);
 let mut v = json!({}); println!("{:?}", go(&mut v, "go")); println!("{}", v); println!("{:?}", go(&mut json!([]), "x")); }
