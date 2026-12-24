use std::collections::HashMap;
fn main() { let d = "d".to_string(); let o: HashMap<String, String> = HashMap::from([("k".to_string(), format!("abcdefghijklmnopqrstuvwxyz{}", 1))]);
 let r = { let t = { o.values().next().unwrap() }; let u = t; u }; println!("{} {}", r, d);
 let r = { let t = o.values().next().unwrap(); t }; println!("{} {}", r, d);
 let r = { let u = { let t = o.values().next().unwrap(); t }; u }; println!("{} {}", r, d);
 let r = { let t: &String = { o.values().next().unwrap() }; t }; println!("{} {}", r, d);
 let r = { let t = if o.len() > 0 { o.values().next().unwrap() } else { &d }; t }; println!("{} {}", r, d);
 let r = { let t = match o.len() { 1 => o.values().next().unwrap(), _ => &d }; let u = t; u }; println!("{} {}", r, d);
 let r = { let t = &o["k"]; let u = { t }; u }; println!("{} {}", r, d);
 let r = { let t = { let k = &d; k }; t }; println!("{} {}", r, d);
}
