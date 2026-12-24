// What a thread that panics holds is dropped, once and in Rust's order, and nothing else is.
use std::sync::{Arc, Mutex, RwLock};
use std::cell::RefCell;
struct Bell { name: String, log: Arc<Mutex<Vec<String>>> }
impl Drop for Bell { fn drop(&mut self) { self.log.lock().unwrap().push(self.name.clone()); } }
fn bell(log: &Arc<Mutex<Vec<String>>>, name: &str) -> Bell { Bell { name: name.to_string(), log: log.clone() } }
struct Pair { a: Bell, b: Bell, n: i32 }
enum Kind { One(Bell), Two { x: Bell, y: i32 }, None }
fn fails(n: i32) -> i32 { if n > 2 { panic!("no {}", n); } n }
fn takes(b: Bell, n: i32) -> i32 { let c = Bell { name: format!("in-{}", b.name), log: b.log.clone() }; let r = fails(n); drop(c); r }
fn deep(log: &Arc<Mutex<Vec<String>>>, n: i32) -> Bell { let b = bell(log, &format!("d{}", n)); if n == 0 { let v: Vec<i32> = Vec::new(); println!("{}", v[fails(1) as usize]); } let inner = deep(log, n - 1); drop(inner); b }
fn early(log: &Arc<Mutex<Vec<String>>>, n: i32) -> Result<i32, String> { let _a = bell(log, "a"); if n == 1 { return Err("one".into()); } let _b = bell(log, "b"); let x: i32 = "7x".parse::<i32>().map_err(|e| e.to_string()).or_else(|e| if n == 2 { Err(e) } else { Ok(3) })?; let _c = bell(log, "c"); Ok(fails(x)) }
fn run(what: &str, f: impl FnOnce(Arc<Mutex<Vec<String>>>) + Send + 'static) {
    let log = Arc::new(Mutex::new(Vec::new())); let l = log.clone();
    let r = std::thread::spawn(move || f(l)).join();
    let seen = log.lock().unwrap().clone(); println!("{}: {} {:?} {}", what, r.is_err(), seen, Arc::strong_count(&log));
}
fn main() {
    run("locals", |l| { let _a = bell(&l, "1"); let _b = bell(&l, "2"); { let _c = bell(&l, "3"); } fails(5); });
    run("moved", |l| { let a = bell(&l, "1"); let b = bell(&l, "2"); drop(a); let v = vec![b, bell(&l, "3")]; let _p = Pair { a: bell(&l, "pa"), b: bell(&l, "pb"), n: 1 }; fails(v.len() as i32 + 1); });
    run("given", |l| { let a = bell(&l, "1"); takes(a, 5); });
    run("given well", |l| { let a = bell(&l, "1"); takes(a, 1); });
    run("deep", |l| { let _x = deep(&l, 3); });
    run("early1", |l| { println!("{:?}", early(&l, 1)); fails(4); }); run("early2", |l| { println!("{:?}", early(&l, 2)); fails(4); }); run("early3", |l| { println!("{:?}", early(&l, 3)); });
    run("loop", |l| { let mut keep = Vec::new(); for i in 0..5 { let b = bell(&l, &i.to_string()); if i == 1 { continue; } if i == 3 { fails(3); } keep.push(b); } });
    run("match", |l| { for k in [Kind::One(bell(&l, "one")), Kind::Two { x: bell(&l, "two"), y: 5 }, Kind::None] { match k { Kind::One(b) => { println!("{}", b.name); } Kind::Two { x, y } => { println!("{}", x.name); fails(y); } Kind::None => println!("none") } } });
    run("option", |l| { let mut o = Some(bell(&l, "o")); let t = o.take(); o = Some(bell(&l, "p")); o.replace(bell(&l, "q")); fails(t.map(|b| b.name.len() as i32).unwrap_or(0) + 5); });
    run("boxed", |l| { let b: Box<Bell> = Box::new(bell(&l, "box")); let a = Arc::new(bell(&l, "arc")); let a2 = a.clone(); let r = std::rc::Rc::new(RefCell::new(bell(&l, "cell"))); r.borrow_mut().name.push('!'); fails(a2.name.len() as i32 + b.name.len() as i32); });
    run("retain", |l| { let mut v: Vec<Bell> = (0..5).map(|i| bell(&l, &i.to_string())).collect(); v.retain(|b| { if b.name == "3" { fails(9); } b.name != "4" }); });
    run("closure", |l| { let b = bell(&l, "held"); let f = move |n: i32| { fails(n) + b.name.len() as i32 }; f(1); f(7); });
    run("assigned", |l| { let mut b = bell(&l, "x"); b = bell(&l, "y"); b.name.push('z'); fails(6); });
    run("map", |l| { let mut m = std::collections::HashMap::new(); m.insert(1, bell(&l, "m1")); m.insert(1, bell(&l, "m2")); m.remove(&1); m.insert(2, bell(&l, "m3")); fails(6); });
    run("unwrap", |l| { let _b = bell(&l, "u"); let e: Result<i32, String> = Err("bad".into()); e.unwrap(); });
    let shared = Arc::new(RwLock::new(1)); let s2 = shared.clone(); let _ = std::thread::spawn(move || { let mut g = s2.write().unwrap(); *g += 1; fails(3); }).join(); println!("{}", Arc::strong_count(&shared));
    let r = std::panic::catch_unwind(|| { fails(8) }); println!("{}", r.is_err());
}
