/* A map shows its entries where they are only as long as nobody changes what the names of the pattern stand for: here a copy is changed. */
struct P { a: String, b: Vec<String>, n: i64 }
fn mk() -> Map<String,P> { let mut m: Map<String,P> = Map::new(); for i in 0..5 { m.insert(format!("a long key for the heap {}", i), P { a: format!("a long value for the heap {}", i), b: vec![format!("long inner text {} for heap", i)], n: i }); } m }
fn main(){ let m = mk(); for (k, v) in &m { v.b.push("another long text for the heap".to_string()); v.a.push_str(k); println!("{} {}", v.b.len(), v.a); } for (k, v) in &m { println!("{} {}", v.b.len(), v.a); } }

