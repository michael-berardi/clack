use std::cell::*;
use std::collections::*;
use std::rc::Rc;
use std::sync::*;
struct D(&'static str);
impl Drop for D {
    fn drop(&mut self) {
        println!("drop {}", self.0);
    }
}
impl D {
    fn n(&self) -> usize {
        self.0.len()
    }
    fn s(&self) -> &str {
        self.0
    }
    fn v(&self) -> Vec<i32> {
        vec![1, 2]
    }
}
fn d(s: &'static str) -> D {
    D(s)
}
fn t0() {
    let n = d("a").n();
    println!("{n}");
}
fn t1() {
    let n = d("a").v().iter().map(|x| x + 1).sum::<i32>();
    println!("{n}");
}
fn t2() {
    d("a").v().iter().for_each(|x| println!("{x}"));
    println!("end");
}
fn t3() {
    let n = d("a").s().to_string();
    println!("{n}");
}
fn t4() {
    let x = d("a").v().into_iter().filter(|x| *x > 1).collect::<Vec<_>>();
    println!("{x:?}");
}
fn t5() {
    let mut l: Vec<String> = vec![];
    l.push(d("a").s().to_string());
    println!("{l:?}");
}
fn t6() {
    let mut l: Vec<&str> = vec![];
    l.push("x");
    let q = d("a");
    l.push(q.s());
    println!("{l:?}");
}
fn t7() {
    let r = &d("a");
    println!("{}", r.n());
}
fn t8() {
    let _ = d("a");
    println!("b");
}
fn t9() {
    let _x = d("a");
    println!("b");
}
fn t10() {
    match d("a").n() {
        1 => println!("one"),
        _ => println!("more"),
    }
    println!("b");
}
fn t11() {
    if d("a").n() == 1 {
        println!("one");
    }
    println!("b");
}
fn t12() {
    let m = Mutex::new(vec![1, 2, 3]);
    let total: i32 = m.lock().unwrap().iter().map(|x| x * 2).sum();
    m.lock().unwrap().push(total);
    println!("{:?}", m);
}
fn t13() {
    let m = Mutex::new(vec!["a", "b"]);
    let first = m.lock().unwrap().iter().find(|x| **x == "b").copied();
    m.lock().unwrap().push("c");
    println!("{:?} {:?}", first, m.lock().unwrap());
}
fn t14() {
    let m = Mutex::new(vec!["a", "b"]);
    let first: Option<&str> = m.lock().unwrap().iter().max().map(|x| *x);
    m.lock().unwrap().push("c");
    println!("{:?} {:?}", first, m.lock().unwrap());
}
fn t15() {
    let m = RefCell::new(vec!["a".to_string()]);
    let v: Vec<String> = m.borrow().iter().map(|s| s.to_uppercase()).collect();
    m.borrow_mut().extend(v);
    println!("{:?}", m.borrow());
}
fn t16() {
    let m: Mutex<HashMap<String, Vec<&str>>> = Mutex::new(HashMap::new());
    for (k, v) in [("a", "x"), ("a", "y")] {
        m.lock().unwrap().entry(k.to_string()).or_insert_with(Vec::new).push(v);
    }
    println!("{:?}", m.lock().unwrap());
}
fn t17() {
    let m: Mutex<HashMap<&str, i32>> = Mutex::new(HashMap::new());
    m.lock().unwrap().entry("a").and_modify(|n| *n += 1).or_insert(1);
    m.lock().unwrap().entry("a").and_modify(|n| *n += 1).or_insert(1);
    println!("{:?}", m.lock().unwrap());
}
fn t18() {
    let m = Mutex::new(BTreeMap::new());
    m.lock().unwrap().insert("k", 1);
    let k: Vec<&str> = m.lock().unwrap().keys().copied().collect();
    println!("{:?} {}", k, m.lock().unwrap().len());
}
fn t19() {
    let q = Mutex::new(VecDeque::from([1, 2]));
    while let Some(x) = {
        let mut g = q.lock().unwrap();
        g.pop_front()
    } {
        if x == 1 {
            q.lock().unwrap().push_back(5);
        }
        print!("{x} ");
    }
    println!();
}
fn t20() {
    let q = Mutex::new(VecDeque::from([1, 2]));
    loop {
        let x = q.lock().unwrap().pop_front();
        match x {
            Some(x) => {
                if x == 1 {
                    q.lock().unwrap().push_back(5);
                }
                print!("{x} ")
            }
            None => break,
        }
    }
    println!();
}
fn t21() {
    let c = Mutex::new(0);
    let inc = || {
        let mut g = c.lock().unwrap();
        *g += 1;
        *g
    };
    println!("{} {} {}", inc(), inc(), c.lock().unwrap());
}
fn t22() {
    let c = Mutex::new(0);
    let add = |n: i32| *c.lock().unwrap() += n;
    add(2);
    add(3);
    println!("{}", c.lock().unwrap());
}
fn t23() {
    let c = Mutex::new(vec![3, 1, 2]);
    c.lock().unwrap().sort_by_key(|x| -x);
    println!("{:?}", c.lock().unwrap());
}
fn t24() {
    let c = Mutex::new(vec![3, 1, 2]);
    let has = c.lock().unwrap().iter().any(|x| *x == 1);
    let p = c.lock().unwrap().iter().position(|x| *x == 2);
    println!("{has} {p:?} {}", c.lock().unwrap().len());
}
fn t25() {
    let m = Mutex::new(vec![1, 2, 3]);
    m.lock().unwrap().iter().for_each(|x| println!("{x}"));
    m.lock().unwrap().push(1);
    let n: Vec<i32> = m.lock().unwrap().iter().map(|x| x + 1).collect();
    println!("{n:?}");
    let k = Mutex::new(1);
    let q: Vec<i32> = [1, 2]
        .iter()
        .map(|x| *k.lock().unwrap() + x)
        .map(|y| {
            *k.lock().unwrap() += 1;
            y
        })
        .collect();
    println!("{q:?}");
}
fn t26() {
    let m = Mutex::new(vec![3, 1]);
    for x in m.lock().unwrap().iter().map(|x| x * 2) {
        println!("{x}");
    }
    m.lock().unwrap().sort();
    let s: i32 = m.lock().unwrap().iter().sum();
    println!("{s} {:?}", m.lock().unwrap());
}
fn t27() {
    let m = Mutex::new(vec![3, 1]);
    let v: Vec<i32> = (0..2).flat_map(|i| m.lock().unwrap().iter().map(|x| x * i).collect::<Vec<_>>()).collect();
    println!("{v:?}");
    let any = m.lock().unwrap().iter().any(|x| *x == 3);
    if any {
        m.lock().unwrap().clear();
    }
    println!("{:?}", m.lock().unwrap().len());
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
    println!("-- 26");
    t26();
    println!("-- 27");
    t27();
}
