use std::collections::{BTreeSet, HashMap, HashSet};
use std::path::{Path, PathBuf};
fn main() {
    let p = vec![1i64, 2]; let k: BTreeSet<i64> = p.iter().map(|x| x * 10).collect();
    for q in p.iter().copied().chain(k.iter().copied()) { print!("{} ", q); } println!();
    for q in p.iter().chain(k.iter()) { print!("{} ", q); } println!();
    for q in k.iter().chain(p.iter()) { print!("{} ", q); } println!();
    let w = vec!["a".to_string()]; let s: HashSet<&str> = w.iter().map(|x| x.as_str()).collect();
    for q in w.iter().map(|x| x.as_str()).chain(s.iter().copied()) { print!("{q} "); } println!();
    let v: Vec<String> = w.iter().map(String::as_str).chain(s.iter().map(|x| *x)).map(|x| x.to_uppercase()).collect(); println!("{:?}", v);
    let paths = vec![PathBuf::from("/a/b")]; let set: HashSet<&Path> = paths.iter().map(|x| x.as_path()).collect();
    for q in paths.iter().map(PathBuf::as_path).chain(set.iter().copied()) { for a in q.ancestors() { print!("{} ", a.display()); } } println!();
    for (a, b) in p.iter().zip(k.iter()) { print!("{a}{b} "); } println!();
    let mut m: HashMap<String, i64> = HashMap::new(); m.insert("k".to_string(), 7);
    println!("{}", p.iter().copied().chain(m.values().copied()).sum::<i64>());
    println!("{:?}", p.iter().chain(k.iter()).filter(|x| **x > 1).max());
    for q in p.iter().map(|x| { print!("[{x}]"); x * 2 }).filter(|x| *x > 2).chain(k.iter().copied()) { print!("{q} "); } println!();
    for (i, q) in p.iter().enumerate().skip(1).map(|(i, x)| x + i as i64).chain(k.iter().copied()).enumerate() { print!("{i}:{q} "); } println!();
    println!("{}", (0..3).chain(k.iter().copied()).map(|x| x.to_string()).collect::<Vec<_>>().join(","));
    println!("{}", std::iter::once(5).chain(k.iter().copied()).count());
    println!("{:?}", [1i64, 5].into_iter().chain(k.iter().copied()).rev().collect::<Vec<i64>>());
}
