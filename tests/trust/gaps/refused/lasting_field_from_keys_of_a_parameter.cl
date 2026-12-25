// CL4005
// The same for a map behind a parameter
use std::collections::HashMap; struct K { v: Vec<&'static str>, name: String, m: HashMap<String, &'static str>, l: Vec<String> } fn k() -> K { K { v: vec!["a"], name: format!("{}", 5), m: HashMap::new(), l: vec![format!("q{}", 1)] } } fn add(a: &mut K, b: &K) { for (n, x) in &b.m { a.v.push(n); } } fn main() { let mut a = k(); let mut b = k(); b.m.insert("k".to_string(), "v"); add(&mut a, &b); println!("{:?} {:?}", a.v, a.m.get("k")); }
