use std::collections::*;
fn em(m: &HashMap<String, Vec<i32>>, n: &str) -> Vec<String> {
    m.get(n).map(|v| v.iter().map(|f| f.to_string()).collect()).unwrap_or_default()
}
fn em2(m: &HashMap<String, Vec<i32>>, n: &str) -> Option<Vec<i32>> {
    m.get(n).map(|v| v.iter().map(|f| f + 1).collect())
}
fn em3(m: &HashMap<String, Vec<i32>>, n: &str) -> i32 {
    m.get(n).map(|v| v.iter().sum()).unwrap_or(0)
}
fn em4(m: &HashMap<String, Vec<i32>>, n: &str) -> HashSet<i32> {
    m.get(n).map(|v| v.iter().copied().collect()).unwrap_or_else(HashSet::new)
}
fn em5<T: Clone>(v: Option<&[T]>) -> Vec<T> {
    v.map(|v| v.iter().cloned().collect()).unwrap_or_default()
}
fn m() -> HashMap<String, Vec<i32>> {
    let mut m = HashMap::new();
    m.insert("a".to_string(), vec![1, 2]);
    m
}
fn t0() {
    println!("{:?} {:?}", em(&m(), "a"), em(&m(), "b"));
}
fn t1() {
    println!("{:?} {:?}", em2(&m(), "a"), em2(&m(), "b"));
}
fn t2() {
    println!("{:?} {:?}", em3(&m(), "a"), em3(&m(), "b"));
}
fn t3() {
    println!("{:?} {:?}", em4(&m(), "a").len(), em4(&m(), "b"));
}
fn t4() {
    println!("{:?}", em5(Some(&[1, 2][..])));
}
fn t5() {
    let x: Vec<char> = Some("ab").map(|s| s.chars().rev().collect()).unwrap_or_default();
    println!("{:?}", x);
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
}
