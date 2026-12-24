use std::collections::{BTreeMap, HashMap};
fn main() { let a = BTreeMap::from([("a".to_string(), vec![1])]); let mut b = BTreeMap::new(); b.insert("a".to_string(), vec![1]); assert_eq!(a, b); println!("{}", a == b); b.insert("c".into(), vec![]); assert_ne!(a, b); println!("{} {}", a == b, a != b);
 let x: HashMap<String, i64> = [("k".to_string(), 1)].into_iter().collect(); let y = x.clone(); assert_eq!(x, y); println!("{}", x == y); let p = (x.clone(), 1); assert_eq!(p, (y, 1)); }
