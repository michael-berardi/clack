// CL4005
use std::collections::HashMap;
fn put<'a>(m: &mut HashMap<&'a str, i32>, k: &'a str) { *m.entry(k).or_insert(0) += 1; }
fn main() { let mut m = HashMap::new(); { let s = String::from("a"); put(&mut m, &s); } println!("{}", m.len()); }
