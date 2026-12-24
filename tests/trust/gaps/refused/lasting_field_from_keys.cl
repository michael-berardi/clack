// CL4005
// The keys of a map belong to it, though its values last
use std::collections::HashMap; struct K { v: Vec<&'static str>, name: String, m: HashMap<String, &'static str>, l: Vec<String> } fn k() -> K { K { v: vec!["a"], name: format!("{}", 5), m: HashMap::new(), l: vec![format!("q{}", 1)] } } fn main() { let mut a = k(); { let mut b = k(); b.m.insert("k".to_string(), "v"); for x in b.m.keys() { a.v.push(x); } } println!("{:?}", a.v); }
