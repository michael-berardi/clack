use std::collections::HashMap;
fn count<'a>(s: &'a str) -> HashMap<&'a str, usize> { let mut m = HashMap::new(); for w in s.split_whitespace() { *m.entry(w).or_insert(0) += 1; } m }
fn main() { let s = "a b a".to_string(); let m = count(&s); let mut k: Vec<_> = m.iter().collect(); k.sort(); println!("{:?}", k); }
