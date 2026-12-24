fn show(x: &String) { println!("{:?}", x); }
fn main() { let c = std::env::args().count() > 0; let d = format!("d{}", 1); let o = vec![format!("abcdefghijklmnopqrstuvwxyz{}", 1)]; let r = if c { o.get(0).unwrap() } else { &d }; show(r); }
