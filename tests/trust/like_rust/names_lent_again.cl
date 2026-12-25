use std::collections::HashMap;
fn two(x: &&String) -> usize { x.len() }
fn first<'a>(x: &&'a String) -> &'a String { *x }
fn main() { let v = vec![format!("a{}", 1), format!("bb{}", 2)]; let mut l: Vec<&String> = vec![]; let mut t = 0;
 for n in v.iter() { t += two(&n); l.push(first(&n)); let q: &&String = &n; t += q.len(); }
 for (i, n) in v.iter().enumerate() { t += two(&n) + i; }
 if let Some(n) = v.get(1) { l.push(first(&n)); } match v.first() { Some(n) => { l.push(first(&n)); } None => {} }
 let mut m: HashMap<&String, usize> = HashMap::new(); for n in &v { m.insert(n, 1); } for n in &v { t += *m.get(&n).unwrap(); if m.contains_key(&n) { t += 1; } }
 let big: Vec<&String> = v.iter().filter(|n| two(n) > 2).collect(); println!("{:?} {} {:?} {}", l, t, big, v.iter().any(|n| l.contains(&n))); }
