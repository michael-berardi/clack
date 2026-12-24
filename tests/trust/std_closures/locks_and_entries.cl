use std::collections::*;
use std::sync::*;
fn t0() {
    let r = RwLock::new(HashMap::new());
    r.write().unwrap().insert(1, "x");
    println!("{:?}", r.read().unwrap().values().cloned().collect::<Vec<_>>());
}
fn t1() {
    let r = Mutex::new(HashMap::new());
    r.lock().unwrap().insert(1, "x");
    println!("{:?}", r.lock().unwrap().values().cloned().collect::<Vec<_>>());
}
fn t2() {
    let r = Mutex::new(HashMap::new());
    r.lock().unwrap().insert(1, 2);
    println!("{:?}", r.lock().unwrap().values().cloned().collect::<Vec<_>>());
}
fn t3() {
    let r = Mutex::new(HashMap::new());
    r.lock().unwrap().insert(1, "x");
    println!("{:?}", r.lock().unwrap().get(&1));
}
fn t4() {
    let r = Mutex::new(Vec::new());
    r.lock().unwrap().push("x");
    println!("{:?}", r.lock().unwrap().len());
}
fn t5() {
    let r = Mutex::new(vec!["a"]);
    println!("{:?}", r.lock().unwrap().iter().cloned().collect::<Vec<_>>());
}
fn t6() {
    let r = Mutex::new(vec!["a"]);
    let n = r.lock().unwrap().iter().filter(|x| **x == "a").count();
    println!("{}", n);
}
fn t7() {
    let mut h = HashMap::new();
    h.insert(1, "x");
    println!("{:?}", h.values().cloned().collect::<Vec<_>>());
}
fn t8() {
    let v = vec![1.5, 2.0];
    let w: Vec<f32> = v.iter().map(|x| x * 2.0).collect();
    println!("{:?}", w);
}
fn t9() {
    let v = vec![1, 2];
    let w: Vec<u8> = v.iter().map(|x| x * 2).collect();
    println!("{:?}", w);
}
fn t10() {
    let v = vec![1, 2];
    let w: u8 = v.iter().map(|x| x * 2).sum();
    println!("{:?}", w);
}
fn t11() {
    println!("{:?}", std::iter::successors(Some(1u32), |x| x.checked_mul(10)).take(4).collect::<Vec<_>>());
}
fn t12() {
    println!(
        "{:?}",
        std::iter::successors(Some("abc".to_string()), |s| if s.is_empty() { None } else { Some(s[1..].to_string()) })
            .map(|s| s.len())
            .sum::<usize>()
    );
}
fn t13() {
    for n in std::iter::successors(Some(1), |n| Some(n * 2)).take_while(|n| *n < 20) {
        print!("{n} ");
    }
}
fn t14() {
    let mut h = HashMap::new();
    h.insert("k", "x");
    let v: Vec<&str> = h.values().cloned().collect();
    println!("{:?}", v);
}
fn t15() {
    let mut h = HashMap::new();
    h.insert("k", "x");
    let v: Vec<&str> = h.values().copied().collect();
    println!("{:?}", v);
}
fn t16() {
    let mut h = HashMap::new();
    h.insert("k", "x");
    let v: Vec<&str> = h.values().map(|v| *v).collect();
    println!("{:?}", v);
}
fn t17() {
    let mut h = HashMap::new();
    h.insert("k", "x");
    let v: Vec<&str> = h.keys().copied().collect();
    println!("{:?}", v);
}
fn t18() {
    let mut h = BTreeMap::new();
    h.insert("k", "x");
    let v: Vec<(&str, &str)> = h.iter().map(|(a, b)| (*a, *b)).collect();
    println!("{:?}", v);
}
fn t19() {
    let mut h = VecDeque::new();
    h.push_back("x");
    let v: Vec<&str> = h.iter().cloned().collect();
    println!("{:?}", v);
}
fn t20() {
    let mut h = HashSet::new();
    h.insert("x");
    let v: Vec<&str> = h.iter().cloned().collect();
    println!("{:?}", v);
}
fn t21() {
    let v: Vec<u8> = (0..3).map(|x| x * 2).collect();
    println!("{:?}", v);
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
    println!("-- 11");
    t11();
    println!("-- 12");
    t12();
    println!("-- 13");
    t13();
    println!("-- 14");
    t14();
    println!("-- 15");
    t15();
    println!("-- 16");
    t16();
    println!("-- 17");
    t17();
    println!("-- 18");
    t18();
    println!("-- 19");
    t19();
    println!("-- 20");
    t20();
    println!("-- 21");
    t21();
}
