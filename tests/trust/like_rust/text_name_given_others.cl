fn show(x: &String) { println!("{:?}", x); }
fn main() { let c = std::env::args().count() > 0; let d = format!("d{}", 1); let o = vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1)]; let r = if c { o.get(0).unwrap() } else { &d }; show(r); let mut t = &d; if c { t = o.get(0).unwrap(); } show(t); for x in 0..2 { t = o.iter().find(|q| q.len() > x).unwrap(); } show(t); }
