fn show(x: &String) { println!("{:?}", x); }
fn main() { let c = std::env::args().filter(|a| a.len() > 0).count() > 0; let d = format!("d{}", 1); let o: Vec<String> = (1..5).map(|i| format!("abcdefghijklmnopqrstuvwxyz{}", i * 3)).collect(); let mut best = &d; for i in 0..o.len() { if let Some(x) = o.get(i) { if x.len() > best.len() { best = x; } } } show(best); println!("{}", c); }
