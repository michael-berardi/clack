use std::collections::{BTreeMap, BTreeSet, HashSet, VecDeque};

#[derive(Debug, Clone, PartialEq, Eq, PartialOrd, Ord, Hash)]
struct Id { kind: String, n: u32 }

fn seen_twice(all: &[&str]) -> Vec<String> {
    let mut seen = HashSet::new(); let mut twice = Vec::new();
    for x in all { if !seen.insert(x.to_string()) { twice.push(x.to_string()); } }
    twice
}

fn main() {
    println!("{:?}", seen_twice(&["a", "b", "a", "c", "b"]));
    let mut s: HashSet<String> = HashSet::new();
    println!("{} {} {}", s.insert("x".to_string()), s.insert("x".to_string()), s.contains("x"));
    println!("{} {} {:?}", s.remove("y"), s.remove("x"), s);
    let a = HashSet::from([1, 2, 3]); let b = HashSet::from([3, 4]);
    let mut only: Vec<i32> = Vec::new(); for x in a.difference(&b) { only.push(*x); } only.sort();
    println!("{:?} {} {} {}", only, a.is_disjoint(&b), a == HashSet::from([3, 2, 1]), a.contains(&2));
    let mut ids: HashSet<Id> = HashSet::new();
    ids.insert(Id { kind: "k".to_string(), n: 1 }); ids.insert(Id { kind: "k".to_string(), n: 1 });
    println!("{} {}", ids.len(), ids.contains(&Id { kind: "k".to_string(), n: 2 }));

    let mut m: BTreeMap<String, Vec<u32>> = BTreeMap::new();
    for (i, w) in ["pear", "fig", "apple", "fig"].iter().enumerate() { m.entry(w.to_string()).or_default().push(i as u32); }
    println!("{:?}", m);
    for (k, v) in &m { println!("{} {}", k, v.len()); }
    if let Some(v) = m.get_mut("fig") { v.push(9); }
    println!("{:?}", m.get("fig")); println!("{:?}", m.remove("pear")); println!("{:?}", m.remove("plum"));
    println!("{:?} {:?}", m.first_key_value(), m.last_key_value());
    println!("{} {}", m.contains_key("apple"), m.len());
    let mut n: BTreeMap<(u8, i64), &str> = BTreeMap::new();
    n.insert((2, -1), "c"); n.insert((1, 5), "b"); n.insert((1, -5), "a");
    println!("{:?}", n); println!("{:?}", n.insert((1, 5), "bb"));
    for (k, v) in n { print!("{}{}{} ", k.0, k.1, v); }
    println!();
    let c = BTreeMap::from([(3, 'c'), (1, 'a')]); println!("{:?} {:?}", c, c.get(&1));

    let mut t: BTreeSet<Id> = BTreeSet::new();
    t.insert(Id { kind: "b".to_string(), n: 1 }); t.insert(Id { kind: "a".to_string(), n: 7 }); println!("{}", t.insert(Id { kind: "a".to_string(), n: 7 }));
    println!("{:?} {:?}", t, t.first().is_some());
    let u = BTreeSet::from(["z", "y"]); for x in &u { print!("{} ", x); } println!("{}", u.contains("z"));

    let mut q: VecDeque<String> = VecDeque::new();
    q.push_back("1".to_string()); q.push_back("2".to_string()); q.push_front("0".to_string());
    println!("{:?} {} {:?} {:?}", q, q.len(), q.front(), q.back());
    println!("{:?}", q.pop_front()); println!("{:?}", q.pop_back()); println!("{:?}", q.get(0));
    let mut w: VecDeque<u64> = VecDeque::from(vec![1, 2, 3]);
    let mut sum = 0;
    for i in 0..1000u64 { w.push_back(i); if let Some(x) = w.pop_front() { sum += x; } }
    println!("{} {} {}", sum, w.len(), w.contains(&999));
    while let Some(x) = w.pop_front() { print!("{} ", x); }
    println!("{:?}", w.pop_front()); println!("{}", w.is_empty());
}
