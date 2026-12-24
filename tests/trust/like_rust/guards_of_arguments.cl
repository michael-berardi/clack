use std::collections::HashMap;
use std::sync::{Arc, Mutex};
struct Loud(&'static str);
impl Drop for Loud { fn drop(&mut self) { println!("end {}", self.0); } }
impl Loud { fn n(&self) -> &str { self.0 } }
fn with<F: FnOnce(&str) -> usize>(s: &str, f: F) -> usize { println!("with {s}"); f(s) }
fn pick<'a, F: FnMut(i32) -> i32>(v: &'a mut Vec<i32>, mut f: F) -> &'a mut i32 { let n = f(0); v[0] += n; &mut v[0] }
fn item(m: &Mutex<HashMap<String, Arc<i32>>>, k: String) -> Arc<i32> { m.lock().unwrap().entry(k).or_insert_with(|| Arc::new(1)).clone() }
fn free<T>(m: &Mutex<T>) -> bool { m.try_lock().is_ok() }
fn main() {
    let m = Mutex::new(HashMap::new());
    println!("{} {}", item(&m, "a".into()), free(&m));
    println!("{}", with(Loud("a").n(), |s| { println!("in {s}"); s.len() }));
    let n = with(Loud("b").n(), |s| s.len()) + 1;
    println!("after {n}");
    let l = Mutex::new(vec![1, 2]);
    *pick(&mut l.lock().unwrap(), |n| { println!("free {}", free(&l)); n + 5 }) += 1;
    println!("{} {:?}", free(&l), l.lock().unwrap());
    let c = *pick(&mut l.lock().unwrap(), |_| 1) + if free(&l) { 100 } else { 0 };
    println!("{c} {}", free(&l));
    for i in 0..2 { let k = with(Loud("c").n(), |s| s.len() + i); println!("round {k}"); }
    match with(Loud("d").n(), |s| s.len()) { 1 => println!("one"), _ => println!("other") }
    if with(Loud("e").n(), |s| s.len()) == 1 { println!("then"); }
}
