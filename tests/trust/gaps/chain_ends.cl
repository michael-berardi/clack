use std::collections::BTreeMap;
fn show<T: std::fmt::Debug>(t: T) { println!("{:?}", t); }
fn first(w: &[String]) -> Option<&String> { w.iter().next() }
fn long(w: &[String]) -> Option<&String> { let r = w.iter().find(|x| x.len() > 1); r }
fn most(l: &[i32]) -> Option<&i32> { l.iter().max() }
struct Row { name: String, tags: Vec<String> }
fn tag(rows: &[Row]) -> Option<(usize, &String)> { rows.iter().map(|r| &r.name).enumerate().max_by_key(|x| x.1.len()) }
fn main() {
    let words = vec!["x".to_string(), "yy".to_string()]; let list = vec![3i32, 1, 2];
    println!("{:?} {:?} {:?} {:?}", first(&words), long(&words), most(&list), first(&[]));
    show(words.iter().next()); show(words.iter().last()); show(words.iter().rev().last()); show(words.iter().nth(1)); show(words.iter().next_back());
    show(words.iter().filter(|x| x.len() > 1).last()); show(words.iter().filter(|x| x.len() > 1).max()); show(words.iter().skip(1).next()); show(words.iter().cloned().last());
    show(words.iter().max_by_key(|x| x.len())); show(words.iter().min_by(|a, b| a.cmp(b))); show(words.iter().reduce(|a, b| if a > b { a } else { b }));
    show(words.iter().enumerate().last()); show(words.iter().zip(list.iter()).next()); show(words.iter().map(|w| w.as_str()).max()); show(words.iter().find_map(|w| w.strip_prefix("y")));
    show(list.iter().max()); show(list.iter().min()); show(list.iter().copied().max()); show(list.iter().rev().max());
    let kept: Option<&String> = words.iter().next(); if let Some(w) = kept { println!("{}", w.len()); }
    let rows = vec![Row { name: "ab".to_string(), tags: vec!["t".to_string()] }, Row { name: "c".to_string(), tags: Vec::new() }];
    println!("{:?} {:?}", tag(&rows), rows.iter().flat_map(|r| r.tags.iter()).last());
    let map: BTreeMap<String, i32> = BTreeMap::from([("k".to_string(), 1), ("l".to_string(), 2)]); show(map.iter().last()); show(map.keys().next()); show(map.values().max());
}
