struct P { m: Map<String, Vec<i64>> }
fn main() { let mut m: Map<String, i64> = Map::new(); m.insert("a", 1); m.insert("b", 2); println!("{:?} {}", m, m); m.remove("a"); println!("{:?}", m); let mut p = P { m: Map::new() }; p.m.insert("k", vec![1, 2]); println!("{:?}", p); }
