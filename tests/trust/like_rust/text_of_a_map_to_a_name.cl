use std::collections::HashMap;
fn show(x: &String) { println!("{:?}", x); }
fn main() { let c = std::env::args().filter(|a| a.len() > 0).count() > 0; let d = format!("d{}", 1); let o: Vec<String> = (1..5).map(|i| format!("abcdefghijklmnopqrstuvwxyz{}", i * 3)).collect(); let mut m: HashMap<String, String> = HashMap::new(); m.insert("k".into(), o[0].clone()); let mut r = &d; if c { r = m.get("k").unwrap(); } show(r); let mut z = &d; for (_, v) in &m { z = v; } show(z); let mut y = &d; for v in m.values() { y = v; } show(y); let q = if c { m.values().next().unwrap() } else { &d }; show(q); }
