use std::collections::hash_map::DefaultHasher; use std::hash::{Hash, Hasher};
fn main() { let mut a = DefaultHasher::new(); ("a", 1u64, "b".to_string(), Some(3i64)).hash(&mut a); let mut b = DefaultHasher::new(); ("a", 1u64, "b".to_string(), Some(3i64)).hash(&mut b); println!("{}", a.finish() == b.finish()); }
