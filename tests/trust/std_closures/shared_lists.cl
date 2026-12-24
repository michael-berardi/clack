use std::collections::*;
use std::rc::*;
use std::sync::*;
struct S {
    a: Arc<[i32]>,
    n: Arc<str>,
    r: Rc<str>,
}
fn sum(v: &[i32]) -> i32 {
    v.iter().sum()
}
fn t0() {
    let r: Arc<[i32]> = Arc::from(vec![1, 2]);
    println!("{:?} {}", r, r.len());
    println!("{}", sum(&r));
    for x in r.iter() {
        println!("{x}");
    }
}
fn t1() {
    let r: Arc<[i32]> = vec![1, 2].into();
    let q = Arc::clone(&r);
    println!("{} {}", q[1], r.iter().map(|x| x * 2).sum::<i32>());
}
fn t3() {
    let v: Arc<[String]> = ["a", "b"].iter().map(|s| s.to_string()).collect::<Vec<_>>().into();
    println!("{}", v.join("-"));
}
fn main() {
    println!("-- 0");
    t0();
    println!("-- 1");
    t1();
    println!("-- 3");
    t3();
}
