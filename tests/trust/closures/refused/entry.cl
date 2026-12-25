// CL4004
fn main() { let mut m: Map<String, i64> = Map::new(); let c = m.entry("a".to_string()).or_insert(1); m.clear(); *c += 1; println!("{}", m.len()); }
