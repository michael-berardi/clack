fn main() { let id = 7; let s = format!("{}\0{id}", 3); let t = format!("{}\0record:{id}", "a"); println!("{} {:?} {}", s.len(), s, t.len()); }
