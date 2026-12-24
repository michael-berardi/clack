use std::cell::{Cell, RefCell};
use std::collections::*;
use std::fmt;
use std::fs;
use std::io::{self, BufRead, BufReader, Cursor, Read, Write};
use std::path::*;
use std::process::Command;
use std::rc::{Rc, Weak};
use std::sync::*;
use std::thread;
use std::time::Duration;
fn all<R: Read>(mut r: R) -> String {
    let mut s = String::new();
    r.read_to_string(&mut s).unwrap();
    s
}
fn put<W: Write>(w: &mut W, s: &str) -> io::Result<()> {
    w.write_all(s.as_bytes())
}
fn dynput(w: &mut dyn Write) {
    writeln!(w, "dyn").unwrap();
}
#[derive(Debug)]
struct Node {
    v: i32,
    kids: RefCell<Vec<Rc<Node>>>,
    up: RefCell<Weak<Node>>,
}
impl Node {
    fn new(v: i32) -> Rc<Node> {
        Rc::new(Node { v, kids: RefCell::new(vec![]), up: RefCell::new(Weak::new()) })
    }
    fn add(p: &Rc<Node>, c: Rc<Node>) {
        *c.up.borrow_mut() = Rc::downgrade(p);
        p.kids.borrow_mut().push(c);
    }
    fn sum(&self) -> i32 {
        self.v + self.kids.borrow().iter().map(|k| k.sum()).sum::<i32>()
    }
}
trait Plugin {
    fn name(&self) -> String;
    fn run(&mut self, x: i32) -> Option<i32>;
}
struct Add(i32);
struct Count {
    n: usize,
}
impl Plugin for Add {
    fn name(&self) -> String {
        "add".into()
    }
    fn run(&mut self, x: i32) -> Option<i32> {
        x.checked_add(self.0)
    }
}
impl Plugin for Count {
    fn name(&self) -> String {
        format!("count{}", self.n)
    }
    fn run(&mut self, x: i32) -> Option<i32> {
        self.n += 1;
        if x > 5 {
            None
        } else {
            Some(x)
        }
    }
}
struct Lru {
    cap: usize,
    m: HashMap<String, i32>,
    q: VecDeque<String>,
}
impl Lru {
    fn get(&mut self, k: &str) -> Option<i32> {
        let v = self.m.get(k).copied()?;
        self.q.retain(|x| x != k);
        self.q.push_back(k.to_string());
        Some(v)
    }
    fn put(&mut self, k: &str, v: i32) {
        if self.m.len() >= self.cap && !self.m.contains_key(k) {
            if let Some(o) = self.q.pop_front() {
                self.m.remove(&o);
            }
        }
        self.q.retain(|x| x != k);
        self.q.push_back(k.to_string());
        self.m.insert(k.to_string(), v);
    }
}
fn compose<A, B, C>(f: impl Fn(A) -> B, g: impl Fn(B) -> C) -> impl Fn(A) -> C {
    move |x| g(f(x))
}
fn group<T, K: Ord, F: Fn(&T) -> K>(v: Vec<T>, f: F) -> BTreeMap<K, Vec<T>> {
    let mut m = BTreeMap::new();
    for x in v {
        m.entry(f(&x)).or_insert_with(Vec::new).push(x);
    }
    m
}
struct Memo<F>
where
    F: Fn(u64) -> u64,
{
    f: F,
    m: RefCell<HashMap<u64, u64>>,
}
impl<F> Memo<F>
where
    F: Fn(u64) -> u64,
{
    fn get(&self, n: u64) -> u64 {
        *self.m.borrow_mut().entry(n).or_insert_with(|| (self.f)(n))
    }
}
fn t0() {
    let mut c = Cursor::new(b"ab\ncd\n".to_vec());
    let mut l = String::new();
    BufReader::new(&mut c).read_line(&mut l).unwrap();
    println!("{:?}", l);
    let mut d = Cursor::new("xyz");
    let mut b = [0u8; 1];
    d.read_exact(&mut b).unwrap();
    println!("{} {}", b[0], all(&mut d));
    println!("{}", all("q".as_bytes()));
}
fn t1() {
    let mut v: Vec<u8> = vec![];
    put(&mut v, "a").unwrap();
    put(&mut &mut v, "b").unwrap();
    dynput(&mut v);
    println!("{}", String::from_utf8_lossy(&v));
}
fn t2() {
    let r = Node::new(1);
    let k = Node::new(2);
    Node::add(&r, k.clone());
    Node::add(&k, Node::new(3));
    println!("{} {:?}", r.sum(), k.up.borrow().upgrade().map(|p| p.v));
    println!("{}", r.kids.borrow().iter().flat_map(|k| k.kids.borrow().iter().map(|x| x.v).collect::<Vec<_>>()).count());
}
fn t3() {
    let mut ps: Vec<Box<dyn Plugin>> = vec![Box::new(Add(2)), Box::new(Count { n: 0 })];
    for x in [1, 5] {
        let r = ps.iter_mut().try_fold(x, |a, p| p.run(a));
        println!("{:?}", r);
    }
    println!("{}", ps.iter().map(|p| p.name()).collect::<Vec<_>>().join(","));
    ps.sort_by_key(|p| std::cmp::Reverse(p.name()));
    println!("{}", ps[0].name());
    if let Some(p) = ps.iter_mut().find(|p| p.name() == "add") {
        println!("{:?}", p.run(1));
    }
}
fn t4() {
    let mut l = Lru { cap: 2, m: HashMap::new(), q: VecDeque::new() };
    l.put("a", 1);
    l.put("b", 2);
    l.get("a");
    l.put("c", 3);
    println!("{:?} {:?} {:?}", l.get("a"), l.get("b"), l.get("c"));
}
fn t5() {
    let f = compose(|x: i32| x + 1, |y| format!("<{y}>"));
    println!("{}", f(1));
    let g = group(vec!["apple", "bob", "cat", "alan"], |s| s.len());
    println!("{:?}", g);
    for (k, v) in &g {
        println!("{k} {}", v.iter().map(|s| s.to_uppercase()).collect::<Vec<_>>().concat());
    }
}
fn t6() {
    let m = Memo { f: |n| n * n, m: RefCell::new(HashMap::new()) };
    println!("{} {} {}", m.get(4), m.get(4), m.m.borrow().len());
}
fn t7() {
    let data = Arc::new((0..100).collect::<Vec<i64>>());
    let hs: Vec<thread::JoinHandle<i64>> = data
        .chunks(25)
        .map(|c| {
            let c = c.to_vec();
            thread::spawn(move || c.iter().map(|x| x * x).sum())
        })
        .collect();
    println!("{}", hs.into_iter().map(|h| h.join().unwrap()).sum::<i64>());
}
fn t8() {
    let o = Command::new("printf").arg("b 2\\na 1\\n").output().unwrap();
    let t = String::from_utf8(o.stdout).unwrap();
    let mut m: Vec<(String, u32)> = t
        .lines()
        .filter_map(|l| {
            let mut p = l.split(' ');
            Some((p.next()?.to_string(), p.next()?.parse().ok()?))
        })
        .collect();
    m.sort();
    println!("{:?}", m);
}
fn t9() {
    let m: HashMap<&str, Box<dyn Fn(f64, f64) -> f64>> =
        HashMap::from([("+", Box::new(|a, b| a + b) as Box<dyn Fn(f64, f64) -> f64>), ("*", Box::new(|a, b| a * b))]);
    let mut st: Vec<f64> = vec![];
    for t in "2 3 + 4 *".split_whitespace() {
        if let Some(f) = m.get(t) {
            let b = st.pop().unwrap();
            let a = st.pop().unwrap();
            st.push(f(a, b));
        } else {
            st.push(t.parse().unwrap());
        }
    }
    println!("{:?}", st);
}
fn t10() {
    let h: BTreeMap<i32, &str> = [(3, "c"), (1, "a"), (2, "b")].into();
    println!("{:?} {:?} {:?}", h.range(2..).map(|(k, v)| format!("{k}{v}")).collect::<Vec<_>>(), h.iter().next_back(), h.first_key_value());
    println!("{:?}", h.values().rev().cloned().collect::<String>());
    let inv: HashMap<_, _> = h.iter().map(|(k, v)| (*v, *k)).collect();
    println!("{}", inv["b"]);
}
fn t11() {
    let c = Cell::new(0);
    let tick = || {
        c.set(c.get() + 1);
        c.get()
    };
    tick();
    println!("{} {}", tick(), c.get());
    let v: Vec<i32> = std::iter::from_fn(|| if c.get() < 6 { Some(tick()) } else { None }).collect();
    println!("{:?}", v);
    println!("{:?}", std::iter::successors(Some(1u32), |x| if *x < 100 { Some(x * 3) } else { None }).collect::<Vec<_>>());
}
fn t12() {
    let v = Arc::new(Mutex::new(HashMap::<String, Vec<i32>>::new()));
    let hs: Vec<_> = (0..4)
        .map(|i| {
            let v = Arc::clone(&v);
            thread::spawn(move || v.lock().unwrap().entry(format!("k{}", i % 2)).or_default().push(i))
        })
        .collect();
    for h in hs {
        h.join().unwrap();
    }
    let g = v.lock().unwrap();
    let mut k: Vec<_> = g.iter().map(|(k, v)| (k.clone(), v.iter().sum::<i32>())).collect();
    k.sort();
    println!("{:?}", k);
}
fn t13() {
    let r: Result<Vec<PathBuf>, String> = ["a", "b/c"]
        .iter()
        .map(|s| {
            let p = Path::new(s).to_path_buf();
            if p.is_absolute() {
                Err(format!("abs {}", p.display()))
            } else {
                Ok(p)
            }
        })
        .collect();
    println!("{:?}", r.map(|v| v.iter().filter_map(|p| p.parent()).map(|p| p.to_string_lossy().len()).collect::<Vec<_>>()));
}
fn t14() {
    let mut s = BTreeSet::new();
    s.extend("hello".chars());
    println!("{:?} {:?}", s, s.iter().rev().take(2).collect::<String>());
    let t: HashSet<char> = s.iter().filter(|c| **c > 'g').copied().collect();
    println!("{}", t.len());
    let mut h = BinaryHeap::new();
    h.extend([3, 1, 2]);
    while let Some(x) = h.pop() {
        print!("{x} ");
    }
    println!();
    println!("{:?}", BinaryHeap::from(vec![1, 5, 2]).into_sorted_vec());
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
}
