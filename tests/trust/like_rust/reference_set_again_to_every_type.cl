use std::collections::HashMap;
fn m(v: &Vec<HashMap<String, i64>>) -> &HashMap<String, i64> { let mut q = &v[0]; for x in v { if x.len() > q.len() { q = x; } } q }
fn a(v: &Vec<[i64; 2]>) -> &[i64; 2] { let mut q = &v[0]; for x in v { if x[0] > q[0] { q = x; } } q }
fn t(v: &Vec<(String, i64)>) -> &(String, i64) { let mut q = &v[0]; for x in v { if x.1 > q.1 { q = x; } } q }
fn o(v: &Vec<Option<String>>) -> &Option<String> { let mut q = &v[0]; for x in v { if x.is_some() { q = x; } } q }
fn s(v: &Vec<String>) -> &String { let mut q = &v[0]; for x in v { if x > q { q = x; } } q }
fn i(v: &Vec<i64>) -> &i64 { let mut q = &v[0]; for x in v { if x > q { q = x; } } q }
fn main() { let mut h = HashMap::new(); h.insert("k".to_string(), 5); println!("{:?} {:?} {:?} {:?} {} {}", m(&vec![HashMap::new(), h]), a(&vec![[1, 2], [3, 4]]), t(&vec![("a".to_string(), 1), ("b".to_string(), 2)]), o(&vec![None, Some("x".to_string())]), s(&vec!["p".to_string(), "q".to_string()]), i(&vec![4, 9, 2])); }
