use std::collections::HashMap;
fn show(x: &String) { println!("{:?}", x); }
fn main() { let c = std::env::args().count() > 0; let d = format!("d{}", 1); let mut m: HashMap<String, String> = HashMap::new(); m.insert("k".into(), format!("abcdefghijklmnopqrstuvwxyz{}", 1)); let q = if !c { &d } else { m.values().next().unwrap() }; show(q); let p = match c { true => m.values().find(|x| x.len() > 3).unwrap(), false => &d }; show(p); let o = { let i = m.values().next(); i.unwrap() }; show(o); let l = loop { if c { break m.values().last().unwrap(); } }; show(l); }
