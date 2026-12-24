// The entry of a map with texts that are lent, behind a lock and in a cell.
use std::cell::RefCell; use std::collections::{BTreeMap, HashMap}; use std::sync::{Mutex, RwLock};
fn main() {
    let m = Mutex::new(HashMap::new()); { let mut g = m.lock().unwrap(); g.insert("a", 1); *g.entry("a").or_insert(0) += 5; } println!("{:?}", m.lock().unwrap().get("a").copied());
    let c: RefCell<BTreeMap<&str, Vec<i32>>> = RefCell::new(BTreeMap::new()); { let mut g = c.borrow_mut(); g.entry("k").or_default().push(3); g.entry("k").or_default().push(4); } println!("{:?}", c.borrow());
    let text = String::from("one two one"); let w: RwLock<HashMap<&str, usize>> = RwLock::new(HashMap::new());
    { let mut g = w.write().unwrap(); for p in text.split(' ') { *g.entry(p).or_insert(0) += 1; } } println!("{:?} {:?}", w.read().unwrap().get("one"), w.read().unwrap().len());
}
