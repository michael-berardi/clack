use std::cell::*;
use std::collections::*;
use std::rc::*;
use std::sync::*;
struct N {
    v: i32,
    kids: RefCell<Vec<Rc<N>>>,
}
impl N {
    fn sum(&self) -> i32 {
        self.kids.borrow().len() as i32 + self.v
    }
    fn new(v: i32) -> Rc<N> {
        Rc::new(N { v, kids: RefCell::new(vec![]) })
    }
}
fn t0() {
    let r = N::new(1);
    r.kids.borrow_mut().push(N::new(2));
    println!("{}", r.kids.borrow().iter().map(|k| k.v).sum::<i32>());
}
fn t1() {
    let r = N::new(1);
    r.kids.borrow_mut().push(N::new(2));
    for k in r.kids.borrow().iter() {
        println!("{}", k.v);
    }
}
fn t2() {
    let r = N::new(1);
    r.kids.borrow_mut().push(N::new(2));
    println!("{}", r.v + r.kids.borrow().iter().map(|k| k.sum()).sum::<i32>());
}
fn t3() {
    let r = N::new(1);
    r.kids.borrow_mut().push(N::new(2));
    let n: Vec<i32> = r.kids.borrow().iter().map(|k| k.v).collect();
    println!("{:?}", n);
    r.kids.borrow_mut().iter().for_each(|k| println!("{}", k.v));
    println!("{:?}", r.kids.borrow().iter().find(|k| k.v == 2).map(|k| k.v));
    println!("{:?}", r.kids.borrow().iter().any(|k| k.v == 2));
}
fn t4() {
    let r = N::new(1);
    r.kids.borrow_mut().push(N::new(2));
    println!("{}", r.kids.borrow().iter().flat_map(|k| k.kids.borrow().iter().map(|x| x.v).collect::<Vec<_>>()).count());
}
fn t5() {
    let m = Mutex::new(vec![Box::new(|x: i32| x + 1) as Box<dyn Fn(i32) -> i32>]);
    println!("{:?}", m.lock().unwrap().iter().map(|f| f(1)).collect::<Vec<_>>());
    println!("{}", m.lock().unwrap().iter().fold(1, |a, f| f(a)));
}
fn t6() {
    let m = Mutex::new(vec![Rc::new(3)]);
    println!("{:?}", m.lock().unwrap().iter().map(|f| **f).max());
    let g = m.lock().unwrap();
    println!("{}", g.iter().map(|x| **x).sum::<i32>());
    println!("{:?}", g.first().map(Rc::strong_count));
}
fn t7() {
    let m = RefCell::new(HashMap::from([(1, Rc::new(2))]));
    println!("{}", m.borrow().values().map(|v| **v).sum::<i32>());
    println!("{:?}", m.borrow().iter().map(|(k, v)| k + **v).collect::<Vec<_>>());
    println!("{:?}", m.borrow().get(&1).map(|x| Rc::strong_count(x)));
}
fn main() {
    println!("-- 0");
    t0();
    println!("-- 1");
    t1();
    println!("-- 2");
    t2();
    println!("-- 3");
    t3();
    println!("-- 4");
    t4();
    println!("-- 5");
    t5();
    println!("-- 6");
    t6();
    println!("-- 7");
    t7();
}
