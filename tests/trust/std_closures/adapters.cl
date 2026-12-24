use std::cell::{Cell, RefCell};
use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet, VecDeque};
use std::error::Error;
use std::fmt::{self, Display, Write as FmtWrite};
use std::io::{self, BufRead, BufReader, Cursor, Read, Write};
use std::path::{Path, PathBuf};
use std::rc::Rc;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::{mpsc, Arc, Mutex, RwLock};
use std::thread;
use std::time::Duration;
#[derive(Debug, Clone, PartialEq)]
struct Item {
    id: u32,
    name: String,
}
fn items() -> Vec<Item> {
    vec![Item { id: 2, name: "b".into() }, Item { id: 1, name: "a".into() }, Item { id: 3, name: "a".into() }]
}
#[derive(Debug)]
enum E {
    Io(io::Error),
    Num(std::num::ParseIntError),
    Msg(String),
}
impl Display for E {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            E::Io(e) => write!(f, "io {e}"),
            E::Num(e) => write!(f, "num {e}"),
            E::Msg(m) => f.write_str(m),
        }
    }
}
impl Error for E {}
impl From<io::Error> for E {
    fn from(e: io::Error) -> E {
        E::Io(e)
    }
}
impl From<std::num::ParseIntError> for E {
    fn from(e: std::num::ParseIntError) -> E {
        E::Num(e)
    }
}
struct Up {
    n: u32,
    to: u32,
}
impl Iterator for Up {
    type Item = u32;
    fn next(&mut self) -> Option<u32> {
        if self.n >= self.to {
            return None;
        }
        self.n += 1;
        Some(self.n)
    }
}
fn total<I: IntoIterator<Item = i32>>(it: I) -> i32 {
    let mut n = 0;
    for x in it {
        n += x;
    }
    n
}
fn joined<I, S>(it: I) -> String
where
    I: IntoIterator<Item = S>,
    S: AsRef<str>,
{
    it.into_iter().map(|s| s.as_ref().to_string()).collect::<Vec<_>>().join("/")
}
fn evens(v: &[i32]) -> impl Iterator<Item = i32> + '_ {
    v.iter().copied().filter(|x| x % 2 == 0)
}
fn boxed(n: i32) -> Box<dyn Fn(i32) -> i32> {
    Box::new(move |x| x + n)
}
fn num(s: &str) -> Result<i32, E> {
    let n: i32 = s.trim().parse()?;
    if n < 0 {
        return Err(E::Msg(format!("negative {n}")));
    }
    Ok(n)
}
fn dynr(s: &str) -> Result<i32, Box<dyn Error>> {
    let n = num(s)?;
    if n == 7 {
        return Err("seven".into());
    }
    if n == 8 {
        Err(Box::new(E::Msg("eight".to_string())))
    } else {
        Ok(n)
    }
}
fn t0() {
    println!("{}", total(vec![1, 2, 3]));
}
fn t1() {
    println!("{}", total([1, 2, 3]));
}
fn t2() {
    println!("{}", total(1..4));
}
fn t3() {
    println!("{}", total(vec![1, 2, 3].iter().map(|x| x * 2)));
}
fn t4() {
    let m: HashMap<&str, i32> = HashMap::from([("a", 1), ("b", 2)]);
    println!("{}", total(m.values().copied()));
}
fn t5() {
    let s: HashSet<i32> = [1, 2].into_iter().collect();
    println!("{}", total(s));
}
fn t6() {
    println!("{}", joined(vec!["a", "b"]));
}
fn t7() {
    println!("{}", joined(&["a".to_string(), "b".to_string()]));
}
fn t8() {
    println!("{}", joined("a,b".split(',')));
}
fn t9() {
    println!("{:?}", evens(&[1, 2, 4]).map(|x| x + 1).collect::<Vec<_>>());
}
fn t10() {
    println!("{:?}", evens(&[1, 2, 4]).sum::<i32>());
}
fn t11() {
    let f = boxed(3);
    println!("{:?}", [1, 2].iter().map(|x| f(*x)).collect::<Vec<_>>());
}
fn t12() {
    let fs: Vec<Box<dyn Fn(i32) -> i32>> = vec![boxed(1), boxed(2)];
    println!("{:?}", fs.iter().map(|f| f(1)).collect::<Vec<_>>());
}
fn t13() {
    let mut h: HashMap<String, Box<dyn Fn(i32) -> i32>> = HashMap::new();
    h.insert("a".into(), boxed(4));
    println!("{:?}", h.get("a").map(|f| f(1)));
}
fn t14() {
    println!("{:?}", Up { n: 0, to: 5 }.zip("abc".chars()).collect::<Vec<_>>());
}
fn t15() {
    println!("{:?}", Up { n: 0, to: 5 }.map(|x| x * x).filter(|x| x % 2 == 1).collect::<Vec<u32>>());
}
fn t16() {
    println!("{:?}", Up { n: 0, to: 5 }.collect::<HashSet<_>>().len());
}
fn t17() {
    println!("{:?}", Up { n: 0, to: 5 }.map(|x| (x, x.to_string())).collect::<BTreeMap<_, _>>());
}
fn t18() {
    println!("{:?}", Up { n: 0, to: 5 }.enumerate().skip(1).step_by(2).collect::<Vec<_>>());
}
fn t19() {
    println!("{:?}", Up { n: 0, to: 5 }.chain(Up { n: 7, to: 9 }).take_while(|x| *x != 9).collect::<Vec<_>>());
}
fn t20() {
    println!("{:?}", Up { n: 0, to: 5 }.fold(String::new(), |a, x| a + &x.to_string()));
}
fn t21() {
    println!("{:?} {:?}", Up { n: 0, to: 5 }.max(), Up { n: 0, to: 5 }.min_by_key(|x| (*x as i32 - 3).abs()));
}
fn t22() {
    println!("{:?}", Up { n: 0, to: 5 }.partition::<Vec<u32>, _>(|x| *x > 2));
}
fn t23() {
    println!("{:?}", Up { n: 0, to: 3 }.flat_map(|x| vec![x; x as usize]).collect::<Vec<_>>());
}
fn t24() {
    println!("{:?}", Up { n: 0, to: 3 }.flat_map(|x| (0..x)).collect::<Vec<_>>());
}
fn t25() {
    println!(
        "{:?}",
        Up { n: 0, to: 3 }
            .scan(0, |a, x| {
                *a += x;
                Some(*a)
            })
            .collect::<Vec<_>>()
    );
}
fn t26() {
    println!("{:?}", Up { n: 0, to: 3 }.try_fold(0u32, |a, x| a.checked_add(x)));
}
fn t27() {
    let mut it = Up { n: 0, to: 5 }.peekable();
    while let Some(x) = it.next() {
        if let Some(n) = it.peek() {
            print!("{x}<{n} ");
        }
    }
}
fn t28() {
    let mut it = Up { n: 0, to: 5 };
    println!("{:?} {:?} {:?}", it.next(), it.nth(1), it.by_ref().take(1).collect::<Vec<_>>());
    println!("{:?}", it.last());
}
fn t30() {
    println!("{:?} {:?}", num("12").unwrap(), num("x").map_err(|e| e.to_string()));
}
fn t31() {
    println!(
        "{:?} {:?} {:?} {:?}",
        dynr("1").unwrap(),
        dynr("-1").map_err(|e| e.to_string()),
        dynr("7").unwrap_err().to_string(),
        dynr("8").unwrap_err().to_string()
    );
}
fn t32() {
    let r: Result<Vec<i32>, E> = "1,2".split(',').map(num).collect();
    println!("{:?}", r.unwrap());
}
fn t33() {
    let r: Result<Vec<i32>, E> = "1,z".split(',').map(num).collect();
    println!("{}", r.unwrap_err());
}
fn t34() {
    let r: Result<HashMap<String, i32>, E> = ["a=1", "b=2"]
        .iter()
        .map(|s| {
            let (k, v) = s.split_once('=').unwrap();
            num(v).map(|n| (k.to_string(), n))
        })
        .collect();
    println!("{:?}", r.unwrap()["b"]);
}
fn t35() {
    let e: Box<dyn Error> = Box::new(E::Msg("m".into()));
    println!("{} {:?}", e, e);
}
fn t36() {
    let e: Box<dyn Error + Send + Sync> = "text".into();
    println!("{}", e);
}
fn t37() {
    let e: E = io::Error::new(io::ErrorKind::Other, "bad").into();
    println!("{}", e);
}
fn t38() {
    let r: Result<(), Box<dyn Error>> = (|| {
        num("5")?;
        num("q")?;
        Ok(())
    })();
    println!("{}", r.unwrap_err());
}
fn t39() {
    let r = std::fs::read_to_string("/no/x").map_err(E::from);
    println!("{}", r.unwrap_err());
}
fn t40() {
    let r = std::fs::read_to_string("/no/x").map_err(E::Io).unwrap_or_else(|e| e.to_string());
    println!("{}", r);
}
fn t41() {
    let r = "4".parse::<i32>().map_err(E::Num).and_then(|n| if n > 3 { Err(E::Msg("big".into())) } else { Ok(n) });
    println!("{:?}", r.map_err(|e| e.to_string()));
}
fn t42() {
    let mut v = items();
    v.sort_by(|a, b| a.name.cmp(&b.name).then_with(|| b.id.cmp(&a.id)));
    println!("{:?}", v.iter().map(|i| i.id).collect::<Vec<_>>());
}
fn t43() {
    let mut v = items();
    v.sort_by_key(|i| (i.name.clone(), i.id));
    println!("{:?}", v.iter().map(|i| i.id).collect::<Vec<_>>());
}
fn t44() {
    let mut g: BTreeMap<String, Vec<u32>> = BTreeMap::new();
    for i in items() {
        g.entry(i.name).or_default().push(i.id);
    }
    println!("{:?}", g);
}
fn t45() {
    let mut g: HashMap<String, Vec<Item>> = HashMap::new();
    for i in items() {
        g.entry(i.name.clone()).or_insert_with(Vec::new).push(i);
    }
    println!("{:?}", g.get("a").map(|v| v.len()));
}
fn t46() {
    let by: HashMap<u32, Item> = items().into_iter().map(|i| (i.id, i)).collect();
    println!("{:?}", by.get(&1).map(|i| &i.name));
}
fn t47() {
    let by: HashMap<u32, Item> = items().into_iter().map(|i| (i.id, i)).collect();
    let mut k: Vec<_> = by.values().filter(|i| i.name == "a").map(|i| i.id).collect();
    k.sort();
    println!("{:?}", k);
}
fn t48() {
    println!("{:?}", items().iter().find(|i| i.id == 1).map(|i| i.name.as_str()));
}
fn t49() {
    println!("{:?}", items().iter().max_by_key(|i| i.id).cloned());
}
fn t50() {
    println!("{:?}", items().iter().map(|i| i.name.clone()).collect::<BTreeSet<_>>().into_iter().collect::<Vec<_>>());
}
fn t51() {
    let n = Arc::new(AtomicUsize::new(0));
    let hs: Vec<_> = (0..4)
        .map(|i| {
            let n = Arc::clone(&n);
            thread::spawn(move || {
                n.fetch_add(i, Ordering::SeqCst);
            })
        })
        .collect();
    for h in hs {
        h.join().unwrap();
    }
    println!("{}", n.load(Ordering::SeqCst));
}
fn t52() {
    let m = Arc::new(Mutex::new(Vec::new()));
    let hs: Vec<_> = (0..3)
        .map(|i| {
            let m = m.clone();
            thread::spawn(move || m.lock().unwrap().push(i))
        })
        .collect();
    hs.into_iter().for_each(|h| h.join().unwrap());
    let mut v = m.lock().unwrap().clone();
    v.sort();
    println!("{:?}", v);
}
fn t53() {
    let v = vec![1, 2, 3];
    let h = thread::spawn(move || v.iter().sum::<i32>());
    println!("{}", h.join().unwrap());
}
fn t54() {
    let (tx, rx) = mpsc::channel();
    let h = thread::spawn(move || {
        for i in items() {
            tx.send(i).unwrap();
        }
    });
    h.join().unwrap();
    println!("{:?}", rx.iter().map(|i| i.name).collect::<Vec<_>>());
}
fn t55() {
    let (tx, rx) = mpsc::channel::<Box<dyn Fn() -> i32 + Send>>();
    thread::spawn(move || {
        tx.send(Box::new(|| 5)).unwrap();
    });
    for f in rx {
        println!("{}", f());
    }
}
fn t56() {
    let (tx, rx) = mpsc::channel::<Result<i32, String>>();
    tx.send(Ok(1)).unwrap();
    tx.send(Err("e".into())).unwrap();
    drop(tx);
    println!("{:?}", rx.into_iter().collect::<Result<Vec<_>, _>>());
}
fn t57() {
    let (tx, rx) = mpsc::sync_channel(2);
    tx.send((1, "a".to_string())).unwrap();
    drop(tx);
    while let Ok((n, s)) = rx.recv() {
        println!("{n}{s}");
    }
}
fn t58() {
    let m = Mutex::new(HashMap::new());
    {
        let mut g = m.lock().unwrap();
        g.insert("a", 1);
        *g.entry("a").or_insert(0) += 5;
    }
    println!("{:?}", m.lock().unwrap().get("a").copied());
}
fn t59() {
    let m = Mutex::new(5);
    let v: Vec<i32> = (0..3).map(|i| *m.lock().unwrap() + i).collect();
    println!("{:?}", v);
}
fn t60() {
    let m = Mutex::new(vec![1, 2]);
    let n = m.lock().map(|g| g.len()).unwrap_or(0);
    println!("{}", n);
}
fn t61() {
    let r = RwLock::new(items());
    println!("{:?}", r.read().unwrap().iter().map(|i| i.id).max());
}
fn t62() {
    let r = Arc::new(RwLock::new(HashMap::new()));
    r.write().unwrap().insert(1, "x");
    println!("{:?}", r.read().unwrap().values().cloned().collect::<Vec<_>>());
}
fn t63() {
    let c = Rc::new(RefCell::new(Vec::new()));
    let d = c.clone();
    let add = move |x: i32| d.borrow_mut().push(x);
    add(1);
    add(2);
    println!("{:?} {}", c.borrow(), c.borrow().iter().sum::<i32>());
}
fn t64() {
    let c = Cell::new(0);
    (0..4).for_each(|i| c.set(c.get() + i));
    println!("{}", c.get());
}
fn t65() {
    let r = Cursor::new("a\nb\n\nc");
    println!("{:?}", r.lines().map(|l| l.unwrap()).filter(|l| !l.is_empty()).collect::<Vec<_>>());
}
fn t66() {
    let r = BufReader::new("x 1\ny 2".as_bytes());
    let m: BTreeMap<String, i32> = r
        .lines()
        .map_while(Result::ok)
        .filter_map(|l| {
            let mut p = l.split(' ');
            Some((p.next()?.to_string(), p.next()?.parse().ok()?))
        })
        .collect();
    println!("{:?}", m);
}
fn t67() {
    let r = Cursor::new("1\nq");
    let v: Result<Vec<String>, io::Error> = r.lines().collect();
    println!("{:?}", v.unwrap());
}
fn t68() {
    let mut s = String::new();
    for i in items().iter() {
        write!(s, "{}{} ", i.id, i.name).unwrap();
    }
    println!("{}", s);
}
fn t69() {
    let mut s = String::new();
    items().iter().for_each(|i| writeln!(s, "{}", i.name).unwrap());
    println!("{:?}", s);
}
fn t70() {
    let mut b: Vec<u8> = Vec::new();
    writeln!(b, "{}", 5).unwrap();
    b.write_all(b"xy").unwrap();
    println!("{:?}", String::from_utf8(b).unwrap());
}
fn t71() {
    let mut o = io::stdout().lock();
    for i in 0..2 {
        writeln!(o, "{i}").unwrap();
    }
}
fn t72() {
    println!("{:?}", std::iter::successors(Some(1), |x| if *x < 50 { Some(x * 3) } else { None }).collect::<Vec<i32>>());
}
fn t73() {
    println!("{:?}", std::iter::once(1).chain(vec![2, 3]).map(|x| x * 2).collect::<VecDeque<_>>());
}
fn t74() {
    println!("{}", (1..=3).map(|d| Duration::from_millis(d * 10)).sum::<Duration>().as_millis());
}
fn t75() {
    println!("{:?}", (1..=5).rev().step_by(2).collect::<Vec<i32>>());
}
fn t76() {
    let v = vec![Some(1), None, Some(3)];
    println!("{:?} {:?}", v.iter().flatten().sum::<i32>(), v.iter().copied().collect::<Option<Vec<i32>>>());
}
fn t77() {
    let v: Vec<Result<i32, String>> = vec![Ok(1), Err("a".into())];
    let (a, b): (Vec<_>, Vec<_>) = v.into_iter().partition(|r| r.is_ok());
    println!("{} {:?}", a.len(), b.into_iter().map(|r| r.unwrap_err()).collect::<Vec<_>>());
}
fn t78() {
    let o: Option<&Item> = None;
    println!("{:?}", o.map(|i| i.id).map_or("none".to_string(), |i| i.to_string()));
}
fn t80() {
    let w: Vec<String> = vec!["b".into(), "a".into()];
    let mut r: Vec<&str> = w.iter().map(|s| s.as_str()).collect();
    r.sort_unstable();
    r.dedup();
    println!("{}", r.join(","));
}
fn t81() {
    let w = ["one", "two"];
    println!("{}", w.iter().map(|s| s.chars().rev().collect::<String>()).collect::<Vec<_>>().join(" "));
}
fn t82() {
    let w = "the cat the dog";
    let mut c: Vec<(String, usize)> = w
        .split_whitespace()
        .fold(HashMap::new(), |mut m: HashMap<String, usize>, w| {
            *m.entry(w.to_string()).or_insert(0) += 1;
            m
        })
        .into_iter()
        .collect();
    c.sort_by(|a, b| b.1.cmp(&a.1).then_with(|| a.0.cmp(&b.0)));
    println!("{:?}", c);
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
    println!("-- 28");
    t28();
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
    println!("-- 41");
    t41();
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
    println!("-- 62");
    t62();
    println!("-- 63");
    t63();
    println!("-- 64");
    t64();
    println!("-- 65");
    t65();
    println!("-- 66");
    t66();
    println!("-- 67");
    t67();
    println!("-- 68");
    t68();
    println!("-- 69");
    t69();
    println!("-- 70");
    t70();
    println!("-- 71");
    t71();
    println!("-- 72");
    t72();
    println!("-- 73");
    t73();
    println!("-- 74");
    t74();
    println!("-- 75");
    t75();
    println!("-- 76");
    t76();
    println!("-- 77");
    t77();
    println!("-- 78");
    t78();
    println!("-- 80");
    t80();
    println!("-- 81");
    t81();
    println!("-- 82");
    t82();
}
