fn main() {
    let mut m: Map<String, i64> = Map::new();
    for w in "a b a c a".split(" ") { *m.entry(w.to_string()).or_insert(0) += 1; }
    println!("{}", m["a"]);
    let mut g: Map<String, Vec<i64>> = Map::new();
    g.entry("x".to_string()).or_insert_with(Vec::new).push(1);
    g.entry("x".to_string()).or_insert_with(|| Vec::new()).push(2);
    g.entry("y".to_string()).or_default().push(3);
    println!("{:?}", g);
    m.entry("a".to_string()).and_modify(|v| *v += 10).or_insert(1);
    println!("{:?}", m);
}
