use std::cell::*;
use std::collections::*;
use std::process::*;
use std::rc::*;
use std::sync::*;
trait Sh {
    fn a(&self) -> i32;
    fn n(&self) -> String {
        format!("n{}", self.a())
    }
}
struct Q(i32);
impl Sh for Q {
    fn a(&self) -> i32 {
        self.0
    }
}
struct Z {
    s: String,
}
impl Sh for Z {
    fn a(&self) -> i32 {
        self.s.len() as i32
    }
}
impl Drop for Q {
    fn drop(&mut self) {
        println!("drop {}", self.0);
    }
}
fn use_it(s: &dyn Sh) -> i32 {
    s.a() * 2
}
fn rc(s: Rc<dyn Sh>) -> i32 {
    s.a()
}
struct H {
    l: Vec<Rc<dyn Sh>>,
    f: Option<Rc<dyn Fn(i32) -> i32>>,
    m: HashMap<String, Arc<dyn Fn(&str) -> String + Send + Sync>>,
}
fn t0() {
    let a: Rc<dyn Sh> = Rc::new(Q(3));
    println!("{} {}", a.a(), a.n());
    let b = a.clone();
    println!("{} {}", Rc::strong_count(&a), b.a());
}
fn t1() {
    let v: Vec<Rc<dyn Sh>> = vec![Rc::new(Q(1)), Rc::new(Z { s: "ab".into() })];
    for x in &v {
        println!("{}", x.a());
    }
    println!("{}", v.iter().map(|x| x.a()).sum::<i32>());
}
fn t2() {
    let a: Rc<dyn Sh> = Rc::new(Q(3));
    println!("{}", use_it(&*a));
    println!("{}", use_it(a.as_ref()));
}
fn t3() {
    println!("{}", rc(Rc::new(Q(4))));
}
fn t5() {
    let mut h = H { l: vec![], f: None, m: HashMap::new() };
    h.l.push(Rc::new(Q(1)));
    h.f = Some(Rc::new(|x| x + 1));
    h.m.insert("up".to_string(), Arc::new(|s| s.to_uppercase()));
    println!("{} {} {}", h.l[0].a(), h.f.as_ref().unwrap()(2), h.m["up"]("abc"));
    if let Some(f) = &h.f {
        println!("{}", f(9));
    }
}
fn t6() {
    let f: Rc<dyn Fn(i32) -> i32> = Rc::new(|x| x + 1);
    let g = {
        let f = f.clone();
        move |x| f(f(x))
    };
    println!("{}", g(1));
}
fn t7() {
    let f: Arc<dyn Fn(i32) -> i32 + Send + Sync> = Arc::new(|x| x + 1);
    let h = {
        let f = Arc::clone(&f);
        std::thread::spawn(move || f(4))
    };
    println!("{} {}", h.join().unwrap(), f(1));
}
fn t8() {
    let m: Arc<Mutex<Vec<Box<dyn Fn() -> i32 + Send>>>> = Arc::new(Mutex::new(vec![]));
    m.lock().unwrap().push(Box::new(|| 4));
    println!("{}", m.lock().unwrap()[0]());
}
fn t9() {
    let b: Option<Box<i32>> = Some(Box::new(1));
    println!("{:?}", b.as_deref().map(|n| n + 1));
    println!("{:?}", b.as_deref());
}
fn t10() {
    let o = Command::new("sh").arg("-c").arg("echo $X $Y").envs([("X", "1"), ("Y", "2")]).output().unwrap();
    println!("{}", String::from_utf8_lossy(&o.stdout));
}
fn t11() {
    let mut m = HashMap::new();
    m.insert("X".to_string(), "7".to_string());
    let o = Command::new("sh").args(["-c", "echo $X"]).envs(&m).output().unwrap();
    println!("{}", String::from_utf8_lossy(&o.stdout));
}
fn t12() {
    let a: Vec<String> = vec!["-n".into(), "x".into()];
    let o = Command::new("echo").args(&a).args(a.iter().map(|s| s.to_uppercase())).output().unwrap();
    println!("{}", String::from_utf8_lossy(&o.stdout));
}
fn t13() {
    let mut o: Option<Box<i32>> = Some(Box::new(1));
    if let Some(x) = o.as_deref_mut() {
        *x += 4;
    }
    println!("{:?}", o);
}
fn t14() {
    struct N {
        v: i32,
        next: Option<Box<N>>,
    }
    let mut l = N { v: 1, next: Some(Box::new(N { v: 2, next: None })) };
    let mut c = Some(&l);
    while let Some(n) = c {
        println!("{}", n.v);
        c = n.next.as_deref();
    }
    l.next.as_deref_mut().unwrap().v = 7;
    let mut m = Some(&mut l);
    while let Some(n) = m {
        n.v += 1;
        println!("{}", n.v);
        m = n.next.as_deref_mut();
    }
}
fn t15() {
    let s: Option<String> = Some("a".into());
    println!("{:?} {}", s.as_deref(), s.as_deref().unwrap_or("z"));
    match s.as_deref() {
        Some("a") => println!("A"),
        _ => println!("B"),
    }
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
}
