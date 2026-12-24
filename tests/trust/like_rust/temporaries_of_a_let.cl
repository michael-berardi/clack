use std::cell::RefCell;
use std::collections::HashMap;
use std::sync::{Arc, Mutex};
// How long a guard without a name lasts: as long as the name of its `let` where a `&` to it, or to a part of it, is written there, and
// else as long as the statement.
struct P { v: Vec<i32>, n: i32 }
struct S<'a> { v: &'a Vec<i32> }
struct Cache { items: Mutex<HashMap<String, Arc<Mutex<i32>>>> }
impl Cache { fn item(&self, key: String) -> Arc<Mutex<i32>> { self.items.lock().unwrap_or_else(|e| e.into_inner()).entry(key).or_insert_with(|| Arc::new(Mutex::new(0))).clone() } }
fn bump(m: &Mutex<HashMap<String, String>>) -> String { m.lock().unwrap().entry("a".to_string()).or_insert_with(|| "x".to_string()).clone() }
fn main() {
    let m = Mutex::new(vec![1, 2, 3]);
    { let r: &mut Vec<i32> = &mut m.lock().unwrap(); r.push(4); println!("{}", m.try_lock().is_err()); }
    { let r: &Vec<i32> = &m.lock().unwrap(); println!("{}", r.len()); }
    let n = m.lock().unwrap().len(); println!("{} {}", n, m.try_lock().is_ok());
    let c = RefCell::new(P { v: vec![1, 2, 3], n: 7 });
    { let v = &c.borrow().v; println!("{} {}", v.len(), c.try_borrow_mut().is_err()); }
    { let e = &c.borrow().v[1]; println!("{} {}", e, c.try_borrow_mut().is_err()); }
    { let p = &mut *c.borrow_mut(); p.n += 1; p.v.push(p.n); }
    { let q = &mut c.borrow_mut().v; q.push(9); }
    let k = c.borrow().v[0]; c.borrow_mut().n = k; println!("{:?} {}", c.borrow().v, c.borrow().n);
    let l = RefCell::new(vec![5, 6]);
    { let s = S { v: &l.borrow() }; let t: (&Vec<i32>, i32) = (&l.borrow(), 1); let o: Option<&Vec<i32>> = Some(&l.borrow()); println!("{} {} {:?} {}", s.v.len(), t.0.len() as i32 + t.1, o, l.try_borrow_mut().is_err()); }
    println!("{}", l.try_borrow_mut().is_ok());
    let cache = Cache { items: Mutex::new(HashMap::new()) };
    *cache.item("a".to_string()).lock().unwrap() += 2; println!("{} {}", cache.item("a".to_string()).lock().unwrap(), cache.items.try_lock().is_ok());
    println!("{}", bump(&Mutex::new(HashMap::new())));
}
