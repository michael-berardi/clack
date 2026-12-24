use std::cell::RefCell;
use std::rc::{Rc, Weak};
use std::sync::Arc;
struct D(&'static str);
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } }
trait Say { fn say(&self) -> String; fn set(&mut self, n: i64); }
struct A { n: i64, d: D }
struct Z;
impl Say for A { fn say(&self) -> String { format!("A{} {}", self.n, self.d.0) } fn set(&mut self, n: i64) { self.n = n; } }
impl Say for Z { fn say(&self) -> String { "Z".to_string() } fn set(&mut self, _n: i64) {} }
struct Tree { name: String, up: RefCell<Weak<Tree>>, kids: RefCell<Vec<Rc<Tree>>> }
impl Drop for Tree { fn drop(&mut self) { println!("tree {} up {}", self.name, self.up.borrow().upgrade().is_some()); } }
#[derive(Clone, Debug, PartialEq, Default)]
struct P { x: i64, s: String }
enum L { Cons(i64, Box<L>), Nil }
fn sum(l: &L) -> i64 { match l { L::Cons(n, r) => n + sum(r), L::Nil => 0 } }
fn main() {
    // unique or not
    let mut a = Arc::new(P { x: 1, s: "one".to_string() });
    Arc::get_mut(&mut a).unwrap().x = 2;
    let b = a.clone();
    println!("{} {}", Arc::get_mut(&mut a).is_none(), Arc::ptr_eq(&a, &b));
    Arc::make_mut(&mut a).s.push_str(" more");
    println!("{:?} {:?} {} {}", a, b, Arc::ptr_eq(&a, &b), a == b);
    let w = Arc::downgrade(&a);
    println!("{} {} {:?}", Arc::strong_count(&a), Arc::weak_count(&a), Arc::get_mut(&mut a).is_some());
    Arc::make_mut(&mut a).x = 9;
    println!("{:?} {}", a, w.upgrade().is_none());
    let c = a.clone();
    let a = match Arc::try_unwrap(a) { Ok(_) => panic!("shared"), Err(a) => a };
    println!("{:?}", Arc::into_inner(a)); println!("{:?}", Arc::into_inner(c));
    // dyn
    let mut s: Arc<dyn Say> = Arc::new(A { n: 1, d: D("first") });
    Arc::get_mut(&mut s).unwrap().set(5);
    let t = s.clone(); let ws = Arc::downgrade(&t);
    println!("{} {} {} {}", s.say(), t.say(), Arc::strong_count(&s), Arc::ptr_eq(&s, &t));
    let whole = Arc::new(A { n: 7, d: D("second") }); let wh = Arc::downgrade(&whole);
    let as_dyn: Arc<dyn Say> = whole.clone(); let wd: std::sync::Weak<dyn Say> = wh.clone();
    println!("{} {} {}", Arc::strong_count(&whole), Arc::weak_count(&as_dyn), wd.upgrade().map(|x| x.say()).unwrap_or_default());
    drop(whole); println!("one gone"); drop(as_dyn); println!("{} {}", wd.upgrade().is_none(), wh.upgrade().is_none());
    drop(s); println!("s gone"); drop(t); println!("{}", ws.upgrade().is_none());
    let bx: Box<dyn Say> = Box::new(A { n: 3, d: D("boxed") }); let from: Arc<dyn Say> = Arc::from(bx); println!("{}", from.say());
    let all: Vec<Arc<dyn Say>> = vec![from, Arc::new(Z)]; for x in all.iter() { println!("{}", x.say()); }
    let f: Arc<dyn Fn(i64) -> i64 + Send + Sync> = { let k = 4; Arc::new(move |n| n * k) }; let g = f.clone(); println!("{} {}", f(2), g(3));
    // cycles
    let root = Rc::new(Tree { name: "root".to_string(), up: RefCell::new(Weak::new()), kids: RefCell::new(vec![]) });
    let kid = Rc::new(Tree { name: "kid".to_string(), up: RefCell::new(Weak::new()), kids: RefCell::new(vec![]) });
    *kid.up.borrow_mut() = Rc::downgrade(&root); root.kids.borrow_mut().push(kid.clone());
    println!("{} {} {}", Rc::strong_count(&kid), Rc::weak_count(&root), kid.up.borrow().upgrade().unwrap().name);
    drop(root); println!("{} {}", Rc::strong_count(&kid), kid.up.borrow().upgrade().is_none());
    // lists, texts, units, boxes
    let l: Arc<[i64]> = Arc::from(vec![1, 2, 3]); let l2 = l.clone(); println!("{:?} {} {}", l, l2.len(), l2.iter().sum::<i64>());
    let st: Arc<str> = Arc::from("text"); let st2: Arc<str> = "text".into(); println!("{} {} {}", st, st == st2, Arc::ptr_eq(&st, &st2));
    let u = Rc::new(()); let u2 = u.clone(); println!("{:?} {}", u2, Rc::strong_count(&u));
    let l = L::Cons(1, Box::new(L::Cons(2, Box::new(L::Nil)))); println!("{}", sum(&l));
    let mut bb = Box::new(P::default()); bb.x = 3; let cc = bb.clone(); *bb = P { x: 4, s: "n".to_string() }; let P { x, s } = *bb; println!("{} {} {:?}", x, s, cc);
    let d = Box::new(D("in a box")); let out = *d; println!("out {}", out.0);
    let e: Result<i64, Box<dyn std::error::Error>> = "x".parse::<i64>().map_err(|e| e.into()); println!("{}", e.unwrap_err());
    let nested: Arc<Box<P>> = Arc::new(Box::new(P { x: 1, s: String::new() })); println!("{}", nested.x);
}
