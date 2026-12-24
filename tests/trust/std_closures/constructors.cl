use std::cmp::Reverse;
use std::collections::*;
#[derive(Debug, Clone, PartialEq)]
struct W<T>(T);
#[derive(Debug, Clone, Copy, PartialEq)]
struct N(i32);
#[derive(Debug)]
enum Ev {
    A(i32),
    B(String),
}
fn t0() {
    println!("{:?}", vec![1, 2].into_iter().map(N).collect::<Vec<_>>());
}
fn t1() {
    println!("{:?}", vec![1, 2].into_iter().map(W).collect::<Vec<_>>());
}
fn t2() {
    println!("{:?}", vec![1, 2].into_iter().map(Ev::A).collect::<Vec<_>>());
}
fn t3() {
    println!("{:?}", vec!["a"].into_iter().map(String::from).map(Ev::B).collect::<Vec<_>>());
}
fn t4() {
    println!("{:?}", Some(1).map(N).map(|n| n.0));
}
fn t5() {
    println!("{:?}", Some(1).map(W));
}
fn t6() {
    println!("{:?}", vec![1, 2].into_iter().map(Reverse).max());
}
fn t7() {
    println!("{:?}", vec![1, 2].iter().map(Reverse).max().unwrap().0);
}
fn t8() {
    println!("{:?}", vec![1, 2].iter().map(Some).collect::<Vec<_>>());
}
fn t9() {
    println!("{:?}", vec![1, 2].into_iter().map(Box::new).map(|b| *b).sum::<i32>());
}
fn t10() {
    println!("{:?}", "5".parse::<i32>().map(N).map_err(|e| e.to_string()));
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
    println!("-- 8");
    t8();
    println!("-- 9");
    t9();
    println!("-- 10");
    t10();
}
