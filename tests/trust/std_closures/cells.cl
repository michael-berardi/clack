use std::cell::*;
use std::cmp::Reverse;
use std::collections::*;
use std::rc::Rc;
use std::sync::*;
fn t0() {
    let l = RefCell::new(HashMap::new());
    l.borrow_mut().entry("a").or_insert(5);
    println!("{:?}", l.borrow().len());
}
fn t1() {
    let l = RefCell::new(HashMap::new());
    l.borrow_mut().entry("a").or_insert_with(|| 5);
    println!("{:?}", l.borrow().len());
}
fn t2() {
    let l = RefCell::new(HashMap::new());
    *l.borrow_mut().entry("a").or_insert(0) += 1;
    println!("{:?}", l.borrow().len());
}
fn t3() {
    let l = RefCell::new(HashMap::new());
    l.borrow_mut().insert("a", 1);
    println!("{:?}", l.borrow().len());
}
fn t4() {
    let l: RefCell<HashMap<&str, Vec<i32>>> = RefCell::new(HashMap::new());
    l.borrow_mut().entry("a").or_default().push(1);
    println!("{:?}", l.borrow().len());
}
fn t5() {
    let l = Mutex::new(HashMap::new());
    l.lock().unwrap().entry("a").or_insert_with(|| 5);
    println!("{:?}", l.lock().unwrap().len());
}
fn t6() {
    let l = Mutex::new(vec![1]);
    l.lock().unwrap().iter_mut().for_each(|x| *x += 1);
    println!("{:?}", l.lock().unwrap());
}
fn t7() {
    let l = Mutex::new(vec![1, 2]);
    l.lock().unwrap().retain(|x| *x > 1);
    println!("{:?}", l.lock().unwrap());
}
fn t8() {
    let l = Mutex::new(vec![1, 2]);
    let n = l.lock().unwrap().iter().filter(|x| **x > 1).count();
    println!("{} {:?}", n, l.lock().unwrap());
}
fn t9() {
    let l = Mutex::new(vec![1, 2]);
    let f = |x: i32| {
        let mut g = l.lock().unwrap();
        g.push(x);
        g.len()
    };
    f(3);
    println!("{} {:?}", f(4), l.lock().unwrap());
}
fn t10() {
    let l = Mutex::new(vec![1, 2]);
    let f = |x: i32| l.lock().unwrap().push(x);
    f(3);
    f(4);
    println!("{:?}", l.lock().unwrap());
}
fn t11() {
    let l = Mutex::new(vec![1, 2]);
    (0..3).for_each(|i| l.lock().unwrap().push(i));
    println!("{:?}", l.lock().unwrap());
}
fn t12() {
    let l = Mutex::new(Some(3));
    if let Some(x) = l.lock().unwrap().as_mut() {
        *x += 1;
    }
    println!("{:?}", l.lock().unwrap().take());
    println!("{:?}", l.lock().unwrap());
}
fn t13() {
    let l = Mutex::new(Some(3));
    let v = l.lock().unwrap().map(|x| x + 1);
    println!("{:?} {:?}", v, l.lock().unwrap());
}
fn t14() {
    let l = Mutex::new(vec!["a".to_string()]);
    let v: Vec<String> = l.lock().unwrap().drain(..).map(|s| s + "!").collect();
    println!("{:?} {:?}", v, l.lock().unwrap());
}
fn t15() {
    let l = Mutex::new(vec!["a".to_string()]);
    let v = l.lock().map(|g| g.len()).unwrap_or(0);
    println!("{:?} {:?}", v, l.lock().unwrap());
}
fn t16() {
    let l = Mutex::new(vec!["a".to_string()]);
    let v = l.lock().unwrap().first().cloned().unwrap_or_else(String::new);
    println!("{:?} {:?}", v, l.lock().unwrap());
}
fn t17() {
    let l = Mutex::new(BTreeMap::from([("a", 1)]));
    let v = l.lock().unwrap().get("a").map(|x| x * 2);
    println!("{:?} {:?}", v, l.lock().unwrap());
}
fn t18() {
    let l = Mutex::new(BTreeMap::from([("a", 1)]));
    match l.lock().unwrap().get_mut("a") {
        Some(x) => *x += 1,
        None => {}
    }
    println!("{:?}", l.lock().unwrap());
}
fn t19() {
    let r = RwLock::new(vec![3, 1, 2]);
    let m = r.read().unwrap().iter().copied().max();
    r.write().unwrap().sort_by(|a, b| b.cmp(a));
    println!("{:?} {:?}", m, r.read().unwrap());
}
fn t20() {
    let l = Rc::new(RefCell::new(vec![1]));
    let c = {
        let l = l.clone();
        move || {
            l.borrow_mut().push(2);
            l.borrow().len()
        }
    };
    println!("{} {}", c(), c());
}
fn t21() {
    let l = Rc::new(RefCell::new(vec![1]));
    let fs: Vec<Box<dyn Fn()>> = (0..3)
        .map(|i| {
            let l = Rc::clone(&l);
            Box::new(move || l.borrow_mut().push(i)) as Box<dyn Fn()>
        })
        .collect();
    fs.iter().for_each(|f| f());
    println!("{:?}", l.borrow());
}
fn t22() {
    let v = vec![5, 3];
    println!("{:?}", v.iter().copied().map(Reverse).max().map(|r| r.0));
}
fn t23() {
    let mut v = vec![(1, "a"), (2, "b")];
    v.sort_by_key(|&(n, _)| Reverse(n));
    println!("{:?}", v);
}
fn t24() {
    let f = f64::sqrt as fn(f64) -> f64;
    println!("{}", f(4.0));
}
fn t25() {
    let f: fn(f64) -> f64 = f64::sqrt;
    println!("{}", f(4.0));
}
fn t27() {
    let f: Vec<(&str, fn(f64) -> f64)> = vec![("sqrt", f64::sqrt), ("abs", f64::abs)];
    println!("{}", f[0].1(4.0));
}
fn t28() {
    let f: HashMap<&str, fn(f64) -> f64> = HashMap::from([("sqrt", f64::sqrt as fn(f64) -> f64), ("abs", f64::abs)]);
    println!("{}", f["sqrt"](16.0));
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
    println!("-- 22");
    t22();
    println!("-- 23");
    t23();
    println!("-- 24");
    t24();
    println!("-- 25");
    t25();
    println!("-- 27");
    t27();
    println!("-- 28");
    t28();
}
