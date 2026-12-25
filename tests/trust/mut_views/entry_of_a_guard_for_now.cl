use std::collections::HashMap; use std::sync::Mutex;
fn main() { let m: Mutex<HashMap<String, i32>> = Mutex::new(HashMap::new());
    m.lock().unwrap().entry("a".to_string()).or_insert_with(|| 5);
    *m.lock().unwrap().entry("a".to_string()).or_insert_with(|| 5) += 2;
    let n = *m.lock().unwrap().entry("b".to_string()).or_insert_with(|| 8);
    println!("{} {:?} {}", n, m.lock().unwrap().get("a"), m.try_lock().is_ok()); }
