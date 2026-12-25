use std::cell::RefCell; use std::rc::{Rc, Weak}; use std::sync::Arc;
#[derive(Debug, Clone)] struct N { v: i64, next: Option<Box<N>>, up: Option<Weak<i64>>, r: Rc<String>, b: Box<[u8; 2]> }
struct P { a: Box<N>, n: i64 }
fn take(b: Box<String>) -> usize { b.len() }
fn whole(s: String) -> Box<String> { Box::new(s) }
fn main() {
    let r = Rc::new(1); let n = N { v: 1, next: Some(Box::new(N { v: 2, next: None, up: Some(Rc::downgrade(&r)), r: Rc::new("in".into()), b: Box::new([3, 4]) })), up: None, r: Rc::new("out".into()), b: Box::new([1, 2]) };
    println!("{:?}", n); println!("{:#?}", n.next);
    let boxed = Box::new(n.clone()); let f = || boxed.v + boxed.next.as_ref().unwrap().v; println!("{} {}", f(), boxed.r);
    let mut p = P { a: Box::new(n), n: 0 }; { let mut g = || { p.a.v += 5; p.a.v }; g(); g(); } p.n += 1; println!("{} {}", p.a.v, p.n);
    let h = move || p.a.v * 2; println!("{}", h());
    let list = vec![Box::new(1), Box::new(2)]; let mut fs: Vec<Box<dyn Fn() -> i32 + '_>> = Vec::new(); for b in &list { fs.push(Box::new(move || **b * 10)); } for b in &list { fs.push(Box::new(|| **b + 1)); } println!("{:?}", fs.iter().map(|f| f()).collect::<Vec<_>>());
    let c: Arc<RefCell<Vec<i32>>> = Arc::new(RefCell::new(vec![])); { let add = |x| c.borrow_mut().push(x); add(1); add(2); } println!("{:?} {}", c.borrow(), Arc::strong_count(&c));
    let s = String::from("mine"); println!("{} {} {}", take(whole(s.clone())), whole(s.clone()), s); let bs = Box::new(s); let out = *bs; println!("{}", out);
    let fs: Vec<Box<dyn FnOnce() -> String>> = vec![Box::new(move || out + "!"), Box::new(|| "x".to_string())]; for f in fs { println!("{}", f()); }
}
