#[derive(Debug)] struct Guard(&'static str);
fn main() { let v: Vec<Guard> = ["x", "y"].iter().map(|n| Guard(n)).collect(); println!("{:?}", v); let mut w = Vec::new(); for n in ["x", "y"].iter() { w.push(Guard(n)); } for n in &["p", "q"] { w.push(Guard(*n)); } for n in ["r"] { w.push(Guard(n)); } println!("{:?}", w); }
