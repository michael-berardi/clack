use std::collections::*;
use std::env;
use std::fmt;
use std::fs;
use std::io::{self, BufRead, Read, Write};
use std::path::*;
use std::process::*;
use std::rc::Rc;
use std::sync::*;
use std::time::*;
fn tmp(n: &str) -> PathBuf {
    let d = env::temp_dir().join(format!("msw-{}-{n}", std::process::id()));
    let _ = fs::remove_dir_all(&d);
    fs::create_dir_all(&d).unwrap();
    d
}
fn walk(d: &Path, out: &mut Vec<PathBuf>) -> io::Result<()> {
    let mut e: Vec<_> = fs::read_dir(d)?.collect::<Result<Vec<_>, _>>()?;
    e.sort_by_key(|e| e.path());
    for x in e {
        let p = x.path();
        if p.is_dir() {
            walk(&p, out)?;
        } else {
            out.push(p);
        }
    }
    Ok(())
}
fn walk2(d: &Path, f: &mut dyn FnMut(&Path)) -> io::Result<()> {
    for x in fs::read_dir(d)? {
        let p = x?.path();
        if p.is_dir() {
            walk2(&p, f)?;
        } else {
            f(&p);
        }
    }
    Ok(())
}
struct Tree {
    v: i32,
    kids: Vec<Tree>,
}
impl Tree {
    fn sum(&self) -> i32 {
        self.v + self.kids.iter().map(|k| k.sum()).sum::<i32>()
    }
    fn all(&self) -> Vec<i32> {
        std::iter::once(self.v).chain(self.kids.iter().flat_map(|k| k.all())).collect()
    }
    fn depth(&self) -> usize {
        1 + self.kids.iter().map(Tree::depth).max().unwrap_or(0)
    }
}
fn tree() -> Tree {
    Tree { v: 1, kids: vec![Tree { v: 2, kids: vec![] }, Tree { v: 3, kids: vec![Tree { v: 4, kids: vec![] }] }] }
}
struct Bus<'a> {
    on: HashMap<String, Vec<Box<dyn Fn(&str) -> String + 'a>>>,
}
impl<'a> Bus<'a> {
    fn new() -> Self {
        Bus { on: HashMap::new() }
    }
    fn add<F>(&mut self, n: &str, f: F)
    where
        F: Fn(&str) -> String + 'a,
    {
        self.on.entry(n.to_string()).or_insert_with(Vec::new).push(Box::new(f));
    }
    fn emit(&self, n: &str, x: &str) -> Vec<String> {
        self.on.get(n).map(|v| v.iter().map(|f| f(x)).collect()).unwrap_or_default()
    }
}
struct Cache<F: Fn(u64) -> u64> {
    f: F,
    m: HashMap<u64, u64>,
    hits: u32,
}
impl<F: Fn(u64) -> u64> Cache<F> {
    fn new(f: F) -> Self {
        Cache { f, m: HashMap::new(), hits: 0 }
    }
    fn get(&mut self, n: u64) -> u64 {
        if let Some(v) = self.m.get(&n) {
            self.hits += 1;
            return *v;
        }
        let v = (self.f)(n);
        self.m.insert(n, v);
        v
    }
}
fn t0() {
    let d = tmp("a");
    fs::write(d.join("b.txt"), "x\ny\n").unwrap();
    fs::create_dir(d.join("s")).unwrap();
    fs::write(d.join("s/c.rs"), "z").unwrap();
    let mut v = vec![];
    walk(&d, &mut v).unwrap();
    println!("{:?}", v.iter().map(|p| p.strip_prefix(&d).unwrap().display().to_string()).collect::<Vec<_>>());
    fs::remove_dir_all(&d).unwrap();
}
fn t1() {
    let d = tmp("b");
    fs::write(d.join("b.txt"), "x\ny\n").unwrap();
    let mut n = 0;
    let mut names = Vec::new();
    walk2(&d, &mut |p| {
        n += 1;
        names.push(p.file_name().unwrap().to_string_lossy().into_owned());
    })
    .unwrap();
    println!("{n} {:?}", names);
}
fn t2() {
    let d = tmp("c");
    for n in ["b.txt", "a.md", "c.txt"] {
        fs::write(d.join(n), n).unwrap();
    }
    let mut v: Vec<String> = fs::read_dir(&d)
        .unwrap()
        .filter_map(|e| e.ok())
        .map(|e| e.path())
        .filter(|p| p.extension().map_or(false, |x| x == "txt"))
        .filter_map(|p| p.file_stem().and_then(|s| s.to_str()).map(String::from))
        .collect();
    v.sort();
    println!("{:?}", v);
}
fn t3() {
    let d = tmp("d");
    for n in ["b", "a"] {
        fs::write(d.join(n), n.repeat(3)).unwrap();
    }
    let t: u64 = fs::read_dir(&d).unwrap().flatten().filter_map(|e| e.metadata().ok()).filter(|m| m.is_file()).map(|m| m.len()).sum();
    println!("{t}");
}
fn t4() {
    let d = tmp("e");
    let p = d.join("x");
    {
        let mut f = fs::File::create(&p).unwrap();
        (0..3).for_each(|i| writeln!(f, "l{i}").unwrap());
    }
    let l: Vec<String> = io::BufReader::new(fs::File::open(&p).unwrap()).lines().map(|l| l.unwrap()).filter(|l| l != "l1").collect();
    println!("{:?}", l);
    println!("{:?}", fs::read_to_string(&p).unwrap().lines().enumerate().map(|(i, l)| format!("{i}{l}")).collect::<Vec<_>>());
}
fn t5() {
    println!("{:?}", fs::read_to_string("/nope").map_err(|e| e.kind()).unwrap_err());
    println!(
        "{}",
        fs::read_to_string("/nope").map(|s| s.len()).unwrap_or_else(|e| {
            println!("{e}");
            0
        })
    );
}
fn t6() {
    let o = Command::new("printf").args(["a b\nc"].iter()).output().unwrap();
    println!("{:?}", String::from_utf8_lossy(&o.stdout).lines().map(|l| l.split(' ').count()).collect::<Vec<_>>());
}
fn t7() {
    let o = Command::new("sh")
        .arg("-c")
        .arg("echo $X")
        .envs([("X", "1")].iter().map(|(k, v)| (k.to_string(), v.to_string())))
        .output()
        .map(|o| String::from_utf8(o.stdout).unwrap().trim().to_string())
        .unwrap();
    println!("{o}");
}
fn t8() {
    let o: Result<String, String> = Command::new("nope-x")
        .output()
        .map_err(|e| format!("{:?}", e.kind()))
        .and_then(|o| String::from_utf8(o.stdout).map_err(|e| e.to_string()));
    println!("{:?}", o);
}
fn t9() {
    println!("{} {:?} {}", tree().sum(), tree().all(), tree().depth());
}
fn t10() {
    let k = "!".to_string();
    let mut b = Bus::new();
    b.add("a", |s| s.to_uppercase());
    b.add("a", |s| format!("{s}{k}"));
    println!("{:?} {:?}", b.emit("a", "x"), b.emit("b", "x"));
}
fn t11() {
    let k = 3;
    let mut c = Cache::new(|n| n * k);
    println!("{} {} {}", c.get(2), c.get(2), c.hits);
}
fn t12() {
    let mut fns: Vec<(String, Box<dyn FnMut() -> i32>)> = Vec::new();
    let mut n = 0;
    fns.push((
        "a".into(),
        Box::new(move || {
            n += 1;
            n
        }),
    ));
    for (name, f) in fns.iter_mut() {
        println!("{name} {} {}", f(), f());
    }
}
fn t13() {
    let v: Vec<i32> = vec![1, 2, 3];
    let f: Rc<dyn Fn(i32) -> i32> = Rc::new(move |x| x * v.len() as i32);
    let g = Rc::clone(&f);
    println!("{} {}", f(2), [1, 2].iter().map(|x| g(*x)).sum::<i32>());
}
fn t14() {
    let f: Arc<dyn Fn(i32) -> i32 + Send + Sync> = Arc::new(|x| x + 1);
    let hs: Vec<_> = (0..3)
        .map(|i| {
            let f = f.clone();
            std::thread::spawn(move || f(i))
        })
        .collect();
    println!("{:?}", hs.into_iter().map(|h| h.join().unwrap()).collect::<Vec<_>>());
}
fn t15() {
    let o: Option<PathBuf> = Some(PathBuf::from("a/b"));
    println!("{:?} {:?}", o.as_deref().map(|p| p.to_path_buf()), o.as_deref().and_then(Path::file_name));
    println!("{:?}", o.as_ref().map(|p| p.join("c")));
}
fn t16() {
    let o: Option<String> = Some("ab".into());
    println!("{:?} {:?}", o.as_deref().map(str::len), o.as_deref().unwrap_or("x"));
}
fn t17() {
    let o: Option<Vec<i32>> = Some(vec![1]);
    println!("{:?}", o.as_deref().map(|v| v.len()));
    let b: Option<Box<i32>> = Some(Box::new(1));
    println!("{:?}", b.as_deref().map(|n| n + 1));
}
fn t18() {
    let a: Vec<String> = env::args().skip(1).collect();
    println!("{}", a.len());
    println!("{:?}", env::var("NOPE_X").ok().filter(|s| !s.is_empty()).or_else(|| Some("d".to_string())));
    println!("{}", env::vars().filter(|(k, _)| k == "PATH").count());
}
fn t19() {
    let mut s = String::new();
    let n = io::Cursor::new(b"abc".to_vec()).take(2).read_to_string(&mut s).unwrap();
    println!("{n}{s}");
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
}
