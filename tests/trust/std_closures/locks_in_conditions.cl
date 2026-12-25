use std::cell::*;
use std::collections::*;
use std::sync::*;
fn t0() {
    let m = Mutex::new(vec![1]);
    if m.lock().unwrap().len() == 1 {
        m.lock().unwrap().push(2);
    }
    println!("{:?}", m.lock().unwrap());
}
fn t1() {
    let m = Mutex::new(vec![1]);
    while m.lock().unwrap().len() < 4 {
        m.lock().unwrap().push(2);
    }
    println!("{:?}", m.lock().unwrap());
}
fn t2() {
    let m = Mutex::new(vec![1]);
    if m.lock().unwrap().contains(&1) && !m.lock().unwrap().is_empty() {
        m.lock().unwrap().push(2);
    } else {
        m.lock().unwrap().clear();
    }
    println!("{:?}", m.lock().unwrap());
}
fn t3() {
    let m = Mutex::new(vec![1]);
    if m.lock().unwrap().iter().any(|x| *x == 1) {
        m.lock().unwrap().push(2);
    }
    println!("{:?}", m.lock().unwrap());
}
fn t4() {
    let m = RefCell::new(HashMap::from([("a", 1)]));
    if !m.borrow().contains_key("b") {
        m.borrow_mut().insert("b", 2);
    }
    println!("{:?}", m.borrow().len());
}
fn t5() {
    let m = RefCell::new(HashMap::from([("a", 1)]));
    let n = if m.borrow().get("a").is_some() { m.borrow_mut().remove("a") } else { None };
    println!("{:?}", n);
}
fn t6() {
    let v = vec![3, 1, 2];
    let mut w = v.clone();
    w.sort_by_key(|x| -x);
    println!("{:?} {:?}", w, v.iter().map(|x| -x).collect::<Vec<i32>>());
}
fn t7() {
    let v = vec![true, false];
    println!("{:?}", v.iter().map(|x| !x).collect::<Vec<bool>>());
}
fn t8() {
    let v = vec![1.5f64, 2.0];
    println!("{:?}", v.iter().map(|x| -x).fold(0.0, |a, b| a + b));
}
fn t9() {
    let v = vec![("a", 1), ("b", 2)];
    let mut w = v.clone();
    w.sort_by_key(|(_, n)| -n);
    println!("{:?}", w);
}
fn t10() {
    let v = vec![("a", 1), ("b", 2)];
    println!("{:?}", v.iter().max_by_key(|(_, n)| -n));
}
fn t11() {
    let m = Mutex::new(vec![1]);
    let b = m.lock().unwrap().len() == 1 && m.lock().unwrap()[0] == 1 && !m.lock().unwrap().is_empty() || m.lock().unwrap().len() > 4;
    println!("{b}");
    while m.lock().unwrap().len() < 3 && m.lock().unwrap().len() < 9 {
        m.lock().unwrap().push(0);
    }
    println!("{:?}", m.lock().unwrap());
}
fn t12() {
    let m = Mutex::new(Some(3));
    if m.lock().unwrap().is_some_and(|x| x > 2) && m.lock().unwrap().map_or(false, |x| x < 9) {
        *m.lock().unwrap() = None;
    }
    println!("{:?}", m.lock().unwrap());
    let a = [1, 5];
    println!("{}", a.iter().any(|x| m.lock().unwrap().is_none() && m.lock().unwrap().is_none() && *x == 5));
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
}
