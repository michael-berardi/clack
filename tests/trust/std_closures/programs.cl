use std::cell::RefCell;
use std::collections::*;
use std::fmt;
use std::fs;
use std::io::{self, BufRead, BufReader, Cursor, Read, Write};
use std::path::*;
use std::rc::Rc;
use std::sync::atomic::*;
use std::sync::*;
use std::thread;
use std::time::Duration;
#[derive(Debug, Clone, PartialEq, Eq, Hash, PartialOrd, Ord)]
enum Kind {
    A,
    B(String),
    C { n: u32 },
}
#[derive(Debug)]
enum E {
    Io(io::Error),
    Parse(std::num::ParseIntError),
    Other(String),
}
impl From<io::Error> for E {
    fn from(e: io::Error) -> Self {
        E::Io(e)
    }
}
impl From<std::num::ParseIntError> for E {
    fn from(e: std::num::ParseIntError) -> Self {
        E::Parse(e)
    }
}
impl fmt::Display for E {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            E::Io(e) => write!(f, "io {}", e),
            E::Parse(e) => write!(f, "parse {}", e),
            E::Other(s) => write!(f, "other {}", s),
        }
    }
}
impl std::error::Error for E {}
struct Pool {
    tx: Option<mpsc::Sender<Box<dyn FnOnce() + Send + 'static>>>,
    hs: Vec<thread::JoinHandle<()>>,
}
impl Pool {
    fn new(n: usize) -> Pool {
        let (tx, rx) = mpsc::channel::<Box<dyn FnOnce() + Send + 'static>>();
        let rx = Arc::new(Mutex::new(rx));
        let hs = (0..n)
            .map(|_| {
                let rx = Arc::clone(&rx);
                thread::spawn(move || loop {
                    let job = rx.lock().unwrap().recv();
                    match job {
                        Ok(j) => j(),
                        Err(_) => break,
                    }
                })
            })
            .collect();
        Pool { tx: Some(tx), hs }
    }
    fn run<F: FnOnce() + Send + 'static>(&self, f: F) {
        self.tx.as_ref().unwrap().send(Box::new(f)).unwrap();
    }
}
impl Drop for Pool {
    fn drop(&mut self) {
        drop(self.tx.take());
        for h in self.hs.drain(..) {
            h.join().unwrap();
        }
    }
}
fn nums(s: &str) -> Result<Vec<i32>, E> {
    s.lines().map(|l| l.trim().parse::<i32>().map_err(E::from)).collect()
}
fn count(s: &str) -> BTreeMap<String, usize> {
    let mut m = BTreeMap::new();
    for w in s.split_whitespace().map(|w| w.trim_matches(|c: char| !c.is_alphanumeric()).to_lowercase()).filter(|w| !w.is_empty()) {
        *m.entry(w).or_insert(0) += 1;
    }
    m
}
struct Graph {
    e: HashMap<u32, Vec<u32>>,
}
impl Graph {
    fn bfs(&self, s: u32) -> Vec<u32> {
        let mut seen = HashSet::from([s]);
        let mut q = VecDeque::from(vec![s]);
        let mut out = vec![];
        while let Some(n) = q.pop_front() {
            out.push(n);
            if let Some(v) = self.e.get(&n) {
                for &m in v.iter().filter(|m| **m != 99) {
                    if seen.insert(m) {
                        q.push_back(m);
                    }
                }
            }
        }
        out
    }
}
fn t0() {
    let p = Pool::new(3);
    let n = Arc::new(AtomicUsize::new(0));
    for i in 0..10 {
        let n = n.clone();
        p.run(move || {
            n.fetch_add(i, Ordering::SeqCst);
        });
    }
    drop(p);
    println!("{}", n.load(Ordering::SeqCst));
}
fn t1() {
    println!("{:?}", nums("1\n 2\n3"));
    println!("{}", nums("1\nx").unwrap_err());
}
fn t2() {
    let m = count("The cat, the dog. A cat!");
    let mut v: Vec<(&String, &usize)> = m.iter().collect();
    v.sort_by(|a, b| b.1.cmp(a.1).then_with(|| a.0.cmp(b.0)));
    for (w, n) in v.iter().take(3) {
        println!("{w}: {n}");
    }
}
fn t3() {
    let g = Graph { e: HashMap::from([(1, vec![2, 3]), (2, vec![4, 99]), (3, vec![4])]) };
    println!("{:?}", g.bfs(1));
}
fn t4() {
    let mut m: HashMap<Kind, Vec<i32>> = HashMap::new();
    for (i, k) in [Kind::A, Kind::B("x".into()), Kind::C { n: 2 }, Kind::A].into_iter().enumerate() {
        m.entry(k).or_default().push(i as i32);
    }
    let mut v: Vec<_> = m.into_iter().collect();
    v.sort();
    println!("{:?}", v);
}
fn t5() {
    let r = BufReader::new(Cursor::new("a=1\nb=2\n\nc"));
    let m: BTreeMap<String, Option<i32>> = r
        .lines()
        .map(|l| l.unwrap())
        .filter(|l| !l.is_empty())
        .map(|l| match l.split_once('=') {
            Some((k, v)) => (k.to_string(), v.parse().ok()),
            None => (l.clone(), None),
        })
        .collect();
    println!("{:?}", m);
}
fn t6() {
    let p = Path::new("/a/b/c.tar.gz");
    println!("{:?}", p.components().map(|c| c.as_os_str().to_string_lossy().into_owned()).collect::<Vec<_>>());
    println!("{:?}", p.ancestors().skip(1).map(|p| p.display().to_string()).collect::<Vec<_>>().join("|"));
    let q: PathBuf = ["x", "y"].iter().collect();
    println!("{}", q.display());
    println!("{:?}", p.file_stem().and_then(|s| s.to_str()).map(|s| s.len()));
}
fn t7() {
    let c = Rc::new(RefCell::new(vec![]));
    let log = {
        let c = Rc::clone(&c);
        move |s: &str| c.borrow_mut().push(s.to_string())
    };
    log("a");
    log("b");
    println!("{:?} {}", c.borrow(), Rc::strong_count(&c));
}
fn t8() {
    let (tx, rx) = mpsc::channel();
    let hs: Vec<_> = (0..3)
        .map(|i| {
            let tx = tx.clone();
            thread::spawn(move || {
                for k in 0..2 {
                    tx.send(i * 10 + k).unwrap();
                }
            })
        })
        .collect();
    drop(tx);
    for h in hs {
        h.join().unwrap();
    }
    let mut v: Vec<i32> = rx.iter().collect();
    v.sort_unstable();
    println!("{:?}", v);
}
fn t9() {
    let mut v = vec![("b", 2, 1.5), ("a", 2, 0.5), ("c", 1, 2.5)];
    v.sort_by_key(|&(n, k, _)| (std::cmp::Reverse(k), n));
    println!("{:?}", v);
    v.sort_by(|a, b| a.2.partial_cmp(&b.2).unwrap());
    println!("{:?}", v.iter().map(|t| t.0).collect::<String>());
    let (a, b): (Vec<_>, Vec<_>) = v.into_iter().partition(|t| t.1 > 1);
    println!("{} {}", a.len(), b.len());
}
fn t10() {
    let e: Result<i32, Box<dyn std::error::Error>> = (|| {
        let n: i32 = "12".parse()?;
        let f = fs::read_to_string("/nope/x")?;
        Ok(n + f.len() as i32)
    })();
    println!("{}", e.unwrap_err());
}
fn t11() {
    let d: VecDeque<_> = (1..6).collect();
    println!("{:?} {:?}", d.iter().rev().step_by(2).collect::<Vec<_>>(), d.iter().zip(d.iter().skip(1)).map(|(a, b)| a * b).sum::<i32>());
    let mut d2 = d.clone();
    d2.retain(|x| x % 2 == 1);
    d2.rotate_left(1);
    println!("{:?} {:?}", d2, d2.iter().position(|x| *x == 1));
}
fn t12() {
    let cache: Arc<RwLock<HashMap<String, Arc<Vec<u8>>>>> = Default::default();
    let get = |k: &str| -> Arc<Vec<u8>> {
        if let Some(v) = cache.read().unwrap().get(k) {
            return v.clone();
        }
        let v = Arc::new(k.bytes().collect::<Vec<u8>>());
        cache.write().unwrap().insert(k.to_string(), v.clone());
        v
    };
    println!("{} {}", get("abc").len(), get("abc").len());
    println!("{}", cache.read().unwrap().len());
}
fn t13() {
    let s = "héllo wörld";
    println!(
        "{}",
        s.split(' ')
            .map(|w| {
                let mut c = w.chars();
                match c.next() {
                    Some(f) => f.to_uppercase().collect::<String>() + c.as_str(),
                    None => String::new(),
                }
            })
            .collect::<Vec<_>>()
            .join(" ")
    );
    println!("{:?}", s.char_indices().filter(|(_, c)| "aeiouéö".contains(*c)).map(|(i, _)| i).collect::<Vec<_>>());
}
fn t14() {
    let a: [i32; 5] = [5, 3, 8, 1, 9];
    println!("{:?} {:?}", a.iter().copied().max(), a.iter().enumerate().min_by_key(|(_, v)| **v).map(|(i, _)| i));
    println!("{:?}", a.windows(2).map(|w| w[1] - w[0]).collect::<Vec<_>>());
    println!("{:?}", a.chunks(2).map(|c| c.iter().sum::<i32>()).collect::<Vec<_>>());
}
fn t15() {
    static N: AtomicU32 = AtomicU32::new(0);
    static L: OnceLock<HashMap<&'static str, i32>> = OnceLock::new();
    let m = L.get_or_init(|| {
        N.fetch_add(1, Ordering::Relaxed);
        [("a", 1), ("b", 2)].into_iter().collect()
    });
    println!("{} {}", m["a"], L.get_or_init(HashMap::new).len());
    println!("{}", N.load(Ordering::Relaxed));
}
fn t16() {
    let pair = Arc::new((Mutex::new(false), Condvar::new()));
    let p2 = Arc::clone(&pair);
    let h = thread::spawn(move || {
        let (l, c) = &*p2;
        *l.lock().unwrap() = true;
        c.notify_one();
    });
    {
        let (l, c) = &*pair;
        let mut g = l.lock().unwrap();
        while !*g {
            g = c.wait(g).unwrap();
        }
        println!("{}", *g);
    }
    h.join().unwrap();
}
fn t17() {
    let mut out = Vec::new();
    {
        let mut w = io::BufWriter::new(&mut out);
        for (i, s) in ["a", "b"].iter().enumerate() {
            writeln!(w, "{i}:{s}").unwrap();
        }
        w.flush().unwrap();
    }
    print!("{}", String::from_utf8(out).unwrap());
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
}
