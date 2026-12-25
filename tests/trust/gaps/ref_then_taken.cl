use std::collections::HashMap;
fn walk(up: &HashMap<String, Option<String>>, id: &str, to: &str) -> bool {
    let mut current = Some(id.to_string());
    for _ in 0..9 {
        match current {
            Some(ref value) if value == to => return true,
            Some(value) => current = up.get(&value).cloned().flatten(),
            None => return false,
        }
    }
    false
}
fn main() {
    let mut m = HashMap::new(); m.insert("a".to_string(), Some("b".to_string())); m.insert("b".to_string(), Some("c".to_string())); m.insert("c".to_string(), None);
    println!("{} {} {}", walk(&m, "a", "c"), walk(&m, "c", "a"), walk(&m, "x", "y"));
}
