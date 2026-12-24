use std::sync::{Arc, Weak, Mutex};
use std::rc::Rc;
use std::collections::HashMap;
trait Shape: Send + Sync { fn area(&self) -> f64; fn name(&self) -> String { "shape".to_string() } fn grow(&mut self) {} }
struct Sq { side: f64, tag: String }
struct Dot;
impl Shape for Sq { fn area(&self) -> f64 { self.side * self.side } fn name(&self) -> String { self.tag.clone() } fn grow(&mut self) { self.side += 1.0; } }
impl Shape for Dot { fn area(&self) -> f64 { 0.0 } }
impl Drop for Sq { fn drop(&mut self) { println!("drop {}", self.tag); } }
fn sq(n: f64, t: &str) -> Arc<Sq> { Arc::new(Sq { side: n, tag: t.to_string() }) }
struct Holder { shape: Arc<dyn Shape> }
impl Holder { fn new(shape: Arc<dyn Shape>) -> Self { Self { shape } } }
fn as_shape(s: &Arc<Sq>) -> Arc<dyn Shape> { s.clone() }
fn picked(big: bool, s: Arc<Sq>) -> Arc<dyn Shape> { if big { s } else { Arc::new(Dot) } }
trait Node { fn id(&self) -> i32; }
struct Leaf(i32, Mutex<Vec<String>>);
impl Node for Leaf { fn id(&self) -> i32 { self.0 } }
fn main() {
    let s = sq(3.0, "first");
    let h = Holder::new(s.clone());
    println!("{} {} {} {}", h.shape.area(), h.shape.name(), Arc::strong_count(&s), Arc::strong_count(&h.shape));
    let many: Vec<Arc<dyn Shape>> = (0..5).map(|_| as_shape(&s)).collect();
    println!("{} {}", many.len(), Arc::strong_count(&s));
    println!("{}", Arc::ptr_eq(&many[0], &many[1]));
    drop(many);
    let moved = Holder::new(s);
    println!("{} {}", moved.shape.area(), Arc::strong_count(&moved.shape));
    drop(h); println!("one left");
    drop(moved); println!("gone");
    let a = sq(2.0, "weak");
    let w: Weak<dyn Shape> = { let d: Arc<dyn Shape> = a.clone(); Arc::downgrade(&d) };
    println!("{:?}", w.upgrade().map(|x| x.area()));
    let w2 = Arc::downgrade(&a); let w3: Weak<dyn Shape> = w2.clone();
    println!("{:?} {}", w3.upgrade().map(|x| x.name()), Arc::weak_count(&a));
    drop(a);
    println!("{} {} {}", w.upgrade().is_none(), w2.upgrade().is_none(), w3.upgrade().is_none());
    let mut d = picked(true, sq(5.0, "grown"));
    if let Some(x) = Arc::get_mut(&mut d) { x.grow(); }
    println!("{} {}", d.area(), picked(false, sq(1.0, "unused")).area());
    let e = d as Arc<dyn Shape>;
    let t = { let e = e.clone(); std::thread::spawn(move || e.area()) };
    println!("{}", t.join().unwrap());
    let l = Rc::new(Leaf(7, Mutex::new(vec![])));
    let mut by: HashMap<String, Rc<dyn Node>> = HashMap::new();
    by.insert("a".to_string(), l.clone()); by.insert("b".to_string(), l.clone() as Rc<dyn Node>);
    l.1.lock().unwrap().push("x".to_string());
    let mut ids: Vec<i32> = by.values().map(|n| n.id()).collect(); ids.sort();
    println!("{:?} {} {}", ids, Rc::strong_count(&l), l.1.lock().unwrap().len());
    let o: Option<Arc<dyn Shape>> = Some(sq(1.5, "opt")); println!("{}", o.as_ref().unwrap().area());
}
