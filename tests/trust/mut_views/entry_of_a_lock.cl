use std::cell::RefCell;
use std::collections::HashMap;
use std::sync::Mutex;
fn main() {
    let o: Mutex<HashMap<&str, i32>> = Mutex::new(HashMap::new());
    { let mut g = o.lock().unwrap(); *g.entry("a").or_insert(0) += 5; }
    { let mut g = o.lock().unwrap(); let e = g.entry("a").or_insert(1); *e += 2; println!("{}", e); }
    { let mut g = o.lock().unwrap(); let m = &mut *g; m.entry("b").or_insert(7); let k = m.len(); println!("{}", k); }
    let text = String::from("c");
    { let mut g = o.lock().unwrap(); g.entry(&text).or_insert_with(|| 9); }
    let r: RefCell<HashMap<&str, Vec<i32>>> = RefCell::new(HashMap::new());
    { let mut g = r.borrow_mut(); g.entry(&text).or_default().push(4); g.entry("c").or_default().push(5); }
    println!("{:?} {:?}", o.lock().unwrap().get("a").copied(), r.borrow().get("c"));
    println!("{}", o.lock().unwrap().len());
}
