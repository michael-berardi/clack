use std::cell::*;
use std::rc::*;
trait Sh {
    fn a(&self) -> i32;
}
struct Q(i32);
impl Sh for Q {
    fn a(&self) -> i32 {
        self.0
    }
}
fn use_it(s: &dyn Sh) -> i32 {
    s.a() * 2
}
fn t0() {
    let a: Rc<dyn Sh> = Rc::new(Q(3));
    println!("{}", use_it(&*a));
}
fn t1() {
    let a: Rc<dyn Sh> = Rc::new(Q(3));
    println!("{}", use_it(a.as_ref()));
}
fn t2() {
    let a: Rc<dyn Sh> = Rc::new(Q(3));
    let r = &a;
    println!("{}", use_it(&**r));
    println!("{}", r.as_ref().a());
}
fn t3() {
    let a = Rc::new(5);
    let b: &i32 = a.as_ref();
    println!("{}", b);
    let c = Rc::new(vec![1, 2]);
    println!("{}", c.as_ref().len());
}
fn t4() {
    let a: Rc<dyn Sh> = Rc::new(Q(3));
    let w = Rc::downgrade(&a);
    println!("{}", w.upgrade().map(|x| x.a()).unwrap_or(0));
    drop(a);
    println!("{}", w.upgrade().is_none());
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
}
