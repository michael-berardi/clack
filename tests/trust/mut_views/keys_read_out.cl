use std::cell::RefCell;
use std::collections::{BTreeMap, HashMap};
fn names<'a>(m: &HashMap<&'a str, i32>) -> Vec<&'a str> { let mut v: Vec<&'a str> = m.keys().copied().collect(); v.sort(); v }
fn main() {
    let text = String::from("b a"); let mut m = HashMap::new(); for w in text.split(' ') { *m.entry(w).or_insert(0) += 1; }
    let v = names(&m); m.clear(); println!("{:?} {}", v, m.len());
    let l = vec!["x", "yy", "zzz"]; let long = l.iter().filter(|s| s.len() > 1).copied().max(); let first = l.iter().copied().next(); drop(l); println!("{:?} {:?}", long, first);
    let r: RefCell<BTreeMap<&str, i32>> = RefCell::new(BTreeMap::new()); r.borrow_mut().insert("a", 1);
    let k: Vec<&str> = r.borrow().keys().copied().collect(); println!("{:?}", k);
    let k: Vec<&str> = r.borrow().keys().map(|k| *k).collect(); println!("{:?}", k);
    let k: Vec<&str> = r.borrow().keys().map(|&k| k).collect(); println!("{:?}", k);
    let mut k: Vec<&str> = vec![]; for x in r.borrow().keys() { k.push(*x); } for (x, _) in r.borrow().iter() { k.push(x); } println!("{:?}", k);
}
