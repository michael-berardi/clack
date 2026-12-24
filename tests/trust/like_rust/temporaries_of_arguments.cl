// What an argument is made with lasts until the statement with the call is over, also where the function takes a closure.
use std::cell::RefCell; use std::collections::{BTreeMap, HashMap}; use std::sync::Mutex;
struct D(&'static str);
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } }
impl D { fn name(&self) -> &str { self.0 } }
fn with<F: Fn(&str) -> usize>(s: &str, f: F) -> usize { println!("in"); let n = f(s); println!("out"); n }
fn main() {
    let l: RefCell<HashMap<&str, i32>> = RefCell::new(HashMap::new());
    l.borrow_mut().entry("a").or_insert_with(|| 5); *l.borrow_mut().entry("a").or_insert_with(|| 6) += 1; println!("{:?}", l.borrow());
    let t: Mutex<BTreeMap<String, Vec<i32>>> = Mutex::new(BTreeMap::new());
    t.lock().unwrap().entry("k".to_string()).or_insert_with(Vec::new).push(1); let n = t.lock().unwrap().entry("k".to_string()).or_insert_with(Vec::new).len(); println!("{} {:?}", n, t.lock().unwrap());
    println!("{}", with(D("one").name(), |s| s.len())); println!("--");
    let k = with(D("two").name(), |s| s.len()); println!("{}", k);
    with(D("three").name(), |s| s.len()); println!("--");
    let c = RefCell::new(3); let v: Vec<i32> = (0..3).map(|i| *c.borrow_mut() + i).filter(|x| { *c.borrow_mut() += 1; x % 2 == 1 }).collect(); println!("{:?} {}", v, c.borrow());
}
