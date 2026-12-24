use std::collections::{HashMap, HashSet};
struct Tag { owner: String, watch: Vec<String> }
fn main() {
    let tags = vec![Tag { owner: "o1".into(), watch: vec!["a".into(), "b".into()] }, Tag { owner: "o2".into(), watch: vec!["b".into()] }];
    let mut watchers: HashMap<&str, Vec<&str>> = HashMap::new();
    for t in &tags { for w in &t.watch { watchers.entry(w.as_str()).or_default().push(t.owner.as_str()); } }
    let mut touched: HashSet<&str> = HashSet::new();
    if let Some(owners) = watchers.get("b") { touched.extend(owners.iter().copied()); }
    for (_, owners) in &watchers { touched.extend(owners.iter().copied()); }
    let mut all: Vec<String> = touched.into_iter().map(str::to_string).collect(); all.sort(); println!("{:?}", all);
}
