use std::cell::*;
use std::cmp::Reverse;
use std::collections::*;
use std::fmt;
use std::rc::Rc;
use std::sync::atomic::*;
use std::sync::*;
use std::thread;
use std::time::*;
#[derive(Debug, Clone, PartialEq, Eq, Hash, PartialOrd, Ord)]
enum K {
    A,
    B(i32),
}
#[derive(Debug, Clone, PartialEq)]
struct P {
    name: String,
    age: u32,
}
fn ps() -> Vec<P> {
    vec![P { name: "bo".into(), age: 3 }, P { name: "al".into(), age: 2 }, P { name: "cy".into(), age: 3 }]
}
struct Fib {
    a: u64,
    b: u64,
}
impl Iterator for Fib {
    type Item = u64;
    fn next(&mut self) -> Option<u64> {
        let r = self.a;
        self.a = self.b;
        self.b += r;
        Some(r)
    }
}
fn fib() -> Fib {
    Fib { a: 0, b: 1 }
}
struct Guard(&'static str);
impl Drop for Guard {
    fn drop(&mut self) {
        println!("drop {}", self.0);
    }
}
fn apply<F>(f: F) -> i32
where
    F: FnOnce() -> i32,
{
    f()
}
fn adder(n: i32) -> impl Fn(i32) -> i32 {
    move |x| x + n
}
fn boxes() -> Vec<Box<dyn Fn(i32) -> i32>> {
    vec![Box::new(|x| x + 1), Box::new(adder(5))]
}
fn t0() {
    let mut m: BTreeMap<u32, Vec<String>> = BTreeMap::new();
    for p in ps() {
        m.entry(p.age).or_insert_with(Vec::new).push(p.name);
    }
    println!("{:?}", m);
}
fn t1() {
    let mut m: HashMap<u32, Vec<String>> = HashMap::new();
    for p in ps() {
        m.entry(p.age).or_default().push(p.name.clone());
    }
    let mut k: Vec<_> = m.into_iter().collect();
    k.sort();
    println!("{:?}", k);
}
fn t2() {
    let mut m: HashMap<String, i32> = HashMap::new();
    for w in "a b a".split(' ') {
        m.entry(w.to_string()).and_modify(|n| *n += 1).or_insert(1);
    }
    let mut v: Vec<(&String, &i32)> = m.iter().collect();
    v.sort_by(|a, b| b.1.cmp(a.1).then(a.0.cmp(b.0)));
    println!("{:?}", v);
}
fn t3() {
    let mut v = ps();
    v.sort_by_key(|p| (p.age, p.name.clone()));
    println!("{:?}", v.iter().map(|p| p.name.as_str()).collect::<Vec<_>>());
}
fn t4() {
    let mut v = ps();
    v.sort_by_key(|p| Reverse(p.age));
    println!("{:?}", v[0].name);
}
fn t5() {
    let mut v = ps();
    v.sort_by(|a, b| b.age.cmp(&a.age).then_with(|| a.name.cmp(&b.name)));
    println!("{:?}", v.iter().map(|p| &p.name[..]).collect::<Vec<&str>>());
}
fn t6() {
    let v = ps();
    println!("{:?}", v.iter().max_by_key(|p| (p.age, &p.name)).map(|p| &p.name));
}
fn t7() {
    let v = ps();
    println!("{:?}", v.iter().min_by(|a, b| a.name.cmp(&b.name)).unwrap().name);
}
fn t8() {
    let v = ps();
    let m: HashMap<&str, &P> = v.iter().map(|p| (p.name.as_str(), p)).collect();
    println!("{:?}", m["al"].age);
}
fn t9() {
    let v = ps();
    let m: BTreeMap<String, u32> = v.into_iter().map(|p| (p.name, p.age)).collect();
    println!("{:?}", m.values().sum::<u32>());
}
fn t10() {
    let m: BTreeMap<K, i32> = [(K::B(2), 1), (K::A, 2)].into_iter().collect();
    println!("{:?} {:?}", m, m.get(&K::A));
}
fn t11() {
    let s: HashSet<char> = "hello".chars().collect();
    let mut v: Vec<_> = s.into_iter().collect();
    v.sort_unstable();
    println!("{:?}", v);
}
fn t12() {
    let a: BTreeSet<i32> = (1..5).collect();
    let b: BTreeSet<i32> = (3..8).collect();
    println!("{:?} {:?} {:?}", a.intersection(&b).collect::<Vec<_>>(), a.union(&b).cloned().collect::<Vec<i32>>(), &a - &b);
}
fn t13() {
    let mut m = BTreeMap::from([(1, "a"), (2, "b"), (3, "c")]);
    m.retain(|k, _| k % 2 == 1);
    println!("{:?} {:?} {:?}", m, m.first_key_value(), m.range(2..).next());
}
fn t14() {
    let m = BTreeMap::from([(1, 10), (2, 20), (3, 30)]);
    println!("{:?}", m.range(1..=2).map(|(k, v)| k * v).collect::<Vec<i32>>());
}
fn t15() {
    let mut d: VecDeque<i32> = (0..5).collect();
    d.rotate_left(2);
    d.push_front(9);
    println!("{:?} {:?}", d, d.iter().rev().take(2).collect::<Vec<_>>());
}
fn t16() {
    let mut h = BinaryHeap::new();
    for x in [3, 1, 2] {
        h.push(Reverse(x));
    }
    let mut o = vec![];
    while let Some(Reverse(x)) = h.pop() {
        o.push(x);
    }
    println!("{:?}", o);
}
fn t17() {
    let h: BinaryHeap<(u32, &str)> = vec![(1, "a"), (5, "b")].into_iter().collect();
    println!("{:?}", h.into_sorted_vec());
}
fn t18() {
    let c = Arc::new(Mutex::new(0));
    let hs: Vec<_> = (0..4)
        .map(|i| {
            let c = Arc::clone(&c);
            thread::spawn(move || {
                *c.lock().unwrap() += i;
            })
        })
        .collect();
    for h in hs {
        h.join().unwrap();
    }
    println!("{}", *c.lock().unwrap());
}
fn t19() {
    let c = Arc::new(Mutex::new(Vec::new()));
    let hs: Vec<thread::JoinHandle<()>> = (0..4)
        .map(|i| {
            let c = c.clone();
            thread::spawn(move || c.lock().unwrap().push(i))
        })
        .collect();
    hs.into_iter().for_each(|h| h.join().unwrap());
    let mut v = c.lock().unwrap().clone();
    v.sort();
    println!("{:?}", v);
}
fn t20() {
    let hs: Vec<_> = (0..3).map(|i| thread::spawn(move || i * i)).collect();
    println!("{:?}", hs.into_iter().map(|h| h.join().unwrap()).collect::<Vec<i32>>());
}
fn t21() {
    let hs: Vec<_> = (0..3).map(|i| thread::spawn(move || i * i)).collect();
    let t: i32 = hs.into_iter().map(|h| h.join().unwrap()).sum();
    println!("{:?}", t);
}
fn t22() {
    let (tx, rx) = mpsc::channel();
    for i in 0..3 {
        let tx = tx.clone();
        thread::spawn(move || {
            tx.send((i, format!("n{i}"))).unwrap();
        });
    }
    drop(tx);
    let mut v: Vec<(i32, String)> = rx.iter().collect();
    v.sort();
    println!("{:?}", v);
}
fn t23() {
    let (tx, rx) = mpsc::channel::<Box<dyn Fn(i32) -> i32 + Send>>();
    tx.send(Box::new(|x| x + 1)).unwrap();
    drop(tx);
    for f in rx {
        println!("{}", f(1));
    }
}
fn t24() {
    let (tx, rx) = mpsc::sync_channel::<P>(1);
    let h = thread::spawn(move || {
        for p in ps() {
            tx.send(p).unwrap();
        }
    });
    println!("{:?}", rx.into_iter().map(|p| p.name).collect::<Vec<_>>());
    h.join().unwrap();
}
fn t28() {
    let l = Rc::new(RefCell::new(vec![1]));
    let m = Rc::clone(&l);
    let add = move |x| m.borrow_mut().push(x);
    add(2);
    add(3);
    println!("{:?}", l.borrow());
}
fn t29() {
    let l = Rc::new(RefCell::new(HashMap::new()));
    l.borrow_mut().entry("a").or_insert_with(|| 5);
    println!("{:?}", l.borrow().get("a").copied());
}
fn t30() {
    let c = Cell::new(1);
    let inc = || c.set(c.get() + 1);
    inc();
    inc();
    println!("{}", c.get());
}
fn t31() {
    let g = Guard("a");
    apply(move || {
        let _g = g;
        1
    });
    println!("after");
}
fn t32() {
    {
        let v: Vec<Guard> = ["x", "y"].iter().map(|n| Guard(n)).collect();
        println!("{}", v.iter().map(|g| g.0).collect::<String>());
    }
    println!("end");
}
fn t33() {
    println!("{:?}", fib().take_while(|&n| n < 50).filter(|n| n % 2 == 0).collect::<Vec<_>>());
}
fn t34() {
    println!("{:?}", fib().skip(3).step_by(2).take(3).map(|n| n.to_string()).collect::<Vec<_>>().join(","));
}
fn t35() {
    println!("{:?}", fib().zip("abc".chars()).map(|(n, c)| format!("{c}{n}")).collect::<String>());
}
fn t36() {
    println!("{:?}", fib().enumerate().find(|(_, n)| *n > 10));
}
fn t37() {
    println!("{:?}", fib().take(5).fold(String::new(), |s, n| s + &n.to_string()));
}
fn t38() {
    println!("{:?}", fib().take(6).partition::<Vec<u64>, _>(|n| n % 2 == 0));
}
fn t39() {
    let mut it = fib().peekable();
    while let Some(n) = it.next_if(|n| *n < 5) {
        print!("{n} ");
    }
    println!("{:?}", it.peek());
}
fn t40() {
    println!("{:?}", fib().take(4).collect::<VecDeque<_>>());
}
fn t42() {
    println!("{:?}", fib().take(5).max_by_key(|n| n % 3));
}
fn t43() {
    println!("{:?}", boxes().iter().map(|f| f(1)).collect::<Vec<_>>());
}
fn t44() {
    println!("{:?}", boxes().iter().fold(0, |a, f| f(a)));
}
fn t45() {
    let fs: HashMap<&str, fn(f64) -> f64> = HashMap::from([("sqrt", f64::sqrt as fn(f64) -> f64), ("abs", f64::abs)]);
    println!("{}", fs["sqrt"](16.0));
}
fn t46() {
    let mut c: HashMap<String, Box<dyn Fn(&str) -> String>> = HashMap::new();
    c.insert("up".into(), Box::new(|s| s.to_uppercase()));
    println!("{:?}", c.get("up").map(|f| f("x")));
}
fn t47() {
    let m = Mutex::new(vec![1, 2, 3]);
    let t: i32 = m.lock().unwrap().iter().map(|x| x * 2).sum();
    println!("{t}");
    if let Ok(mut g) = m.lock() {
        g.retain(|x| *x > 1);
    }
    println!("{:?}", m.into_inner().unwrap());
}
fn t48() {
    let m = Arc::new(RwLock::new(HashMap::from([("a".to_string(), 1)])));
    {
        let mut w = m.write().unwrap();
        w.entry("b".into()).or_insert(2);
    }
    let r = m.read().unwrap();
    let mut k: Vec<_> = r.keys().cloned().collect();
    k.sort();
    println!("{:?}", k);
}
fn t49() {
    let o: OnceLock<String> = OnceLock::new();
    println!("{} {}", o.get_or_init(|| "x".into()), o.get().is_some());
}
fn t50() {
    static N: LazyLock<Vec<i32>> = LazyLock::new(|| vec![1, 2]);
    println!("{:?}", N.iter().sum::<i32>());
}
fn t51() {
    let d = Duration::from_millis(1500);
    println!("{:?} {:?} {}", d, d.checked_sub(Duration::from_secs(1)), Some(d).map_or(0, |d| d.as_secs()));
}
fn t52() {
    let t = Instant::now();
    let f = || t.elapsed() < Duration::from_secs(5);
    println!("{}", f());
}
fn t53() {
    let v = vec!["a=1", "b=2", "c"];
    let m: BTreeMap<_, _> = v.iter().filter_map(|s| s.split_once('=')).map(|(a, b)| (a.to_string(), b.parse::<i32>().unwrap())).collect();
    println!("{:?}", m);
}
fn t54() {
    let t = "b 2\na 1\n";
    let mut r: Vec<(String, u32)> = t
        .lines()
        .map(|l| {
            let (a, b) = l.split_once(' ').unwrap();
            (a.to_owned(), b.parse().unwrap())
        })
        .collect();
    r.sort_by(|x, y| x.0.cmp(&y.0));
    println!("{:?}", r);
}
fn t55() {
    let r: Result<BTreeMap<String, i32>, std::num::ParseIntError> = ["a=1", "b=x"]
        .iter()
        .map(|s| {
            let (k, v) = s.split_once('=').unwrap();
            Ok((k.to_string(), v.parse::<i32>()?))
        })
        .collect();
    println!("{:?}", r.map_err(|e| e.to_string()));
}
fn t56() {
    let mut m: HashMap<&str, HashMap<&str, i32>> = HashMap::new();
    m.entry("a").or_default().insert("x", 1);
    *m.entry("a").or_default().entry("x").or_insert(0) += 1;
    println!("{:?}", m["a"]["x"]);
}
fn t57() {
    let mut m: BTreeMap<String, i32> = BTreeMap::new();
    m.extend(vec![("a".to_string(), 1)]);
    m.extend([("b", 2)].iter().map(|(k, v)| (k.to_string(), *v)));
    println!("{:?}", m);
}
fn t58() {
    let mut m = BTreeMap::from([("a", 1), ("b", 2)]);
    m.values_mut().for_each(|v| *v *= 10);
    for (_, v) in m.iter_mut() {
        *v += 1;
    }
    println!("{:?}", m);
    if let Some(v) = m.get_mut("a") {
        *v = 0;
    }
    println!("{:?}", m.iter().filter(|(_, v)| **v == 0).map(|(k, _)| *k).collect::<Vec<_>>());
}
fn t59() {
    let v: Vec<i32> = vec![5, 3, 8];
    let (i, m) = v.iter().enumerate().max_by_key(|(_, x)| **x).unwrap();
    println!("{i} {m}");
    println!("{:?}", v.iter().copied().map(Reverse).max().map(|r| r.0));
}
fn t60() {
    let v = [1, 2, 3, 4, 5];
    println!(
        "{:?} {:?} {:?}",
        v.windows(2).map(|w| w[1] - w[0]).collect::<Vec<_>>(),
        v.chunks(2).map(|c| c.to_vec()).collect::<Vec<_>>(),
        v.iter().rev().skip_while(|x| **x > 3).collect::<Vec<_>>()
    );
}
fn t61() {
    let v = ps();
    let g = v.iter().fold(BTreeMap::new(), |mut m: BTreeMap<u32, Vec<&str>>, p| {
        m.entry(p.age).or_default().push(&p.name);
        m
    });
    println!("{:?}", g);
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
    println!("-- 28");
    t28();
    println!("-- 29");
    t29();
    println!("-- 30");
    t30();
    println!("-- 31");
    t31();
    println!("-- 32");
    t32();
    println!("-- 33");
    t33();
    println!("-- 34");
    t34();
    println!("-- 35");
    t35();
    println!("-- 36");
    t36();
    println!("-- 37");
    t37();
    println!("-- 38");
    t38();
    println!("-- 39");
    t39();
    println!("-- 40");
    t40();
    println!("-- 42");
    t42();
    println!("-- 43");
    t43();
    println!("-- 44");
    t44();
    println!("-- 45");
    t45();
    println!("-- 46");
    t46();
    println!("-- 47");
    t47();
    println!("-- 48");
    t48();
    println!("-- 49");
    t49();
    println!("-- 50");
    t50();
    println!("-- 51");
    t51();
    println!("-- 52");
    t52();
    println!("-- 53");
    t53();
    println!("-- 54");
    t54();
    println!("-- 55");
    t55();
    println!("-- 56");
    t56();
    println!("-- 57");
    t57();
    println!("-- 58");
    t58();
    println!("-- 59");
    t59();
    println!("-- 60");
    t60();
    println!("-- 61");
    t61();
}
