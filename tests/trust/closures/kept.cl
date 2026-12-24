struct D(String);
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } }
struct Btn { label: String, click: Option<Box<dyn Fn(&str) -> usize>>, pre: fn(i64) -> i64 }
struct Lazy<T, F: Fn() -> T> { f: F, v: Vec<T> }
impl<T, F: Fn() -> T> Lazy<T, F> {
    fn new(f: F) -> Self { Lazy { f, v: Vec::new() } }
    fn get(&mut self) -> &T { if self.v.is_empty() { self.v.push((self.f)()); } &self.v[0] }
}
struct Tree { n: i64, kids: Vec<Tree> }
fn walk(t: &Tree, depth: usize, f: &dyn Fn(&Tree, usize)) { f(t, depth); for k in &t.kids { walk(k, depth + 1, f); } }
fn walk_mut<F: FnMut(i64)>(t: &Tree, f: &mut F) { f(t.n); for k in &t.kids { walk_mut(k, f); } }
fn retry<T, E>(mut n: i64, f: &mut dyn FnMut(i64) -> Result<T, E>) -> Result<T, E> { loop { match f(n) { Ok(x) => return Ok(x), Err(e) => { if n == 0 { return Err(e); } n -= 1; } } } }
fn fact(n: u64) -> u64 { let go: &dyn Fn(u64) -> u64 = &|x| x * 2; if n == 0 { go(1) } else { n * fact(n - 1) } }
fn pick(up: bool) -> Box<dyn Fn(i64) -> i64> { if up { Box::new(|x| x + 1) } else { let k = 2; Box::new(move |x| x - k) } }
fn table() -> Vec<(&'static str, fn(i64, i64) -> i64)> { fn sub(a: i64, b: i64) -> i64 { a - b } vec![("add", |a, b| a + b), ("sub", sub)] }
fn curry(a: i64) -> impl Fn(i64) -> Box<dyn Fn(i64) -> i64> { move |b| Box::new(move |c| a * 100 + b * 10 + c) }
fn apply<F>(f: F) -> i64 where F: Fn(i64) -> i64 { f(1) + f(2) }
fn boxed(f: impl Fn(i64) -> i64 + 'static) -> Box<dyn Fn(i64) -> i64> { Box::new(f) }
fn main() {
    let d = D("one".to_string());
    { let f: Box<dyn Fn()> = Box::new(move || println!("has {}", d.0)); f(); f(); println!("end"); }
    let d2 = D("two".to_string());
    let g: Box<dyn FnOnce()> = Box::new(move || { let x = d2; println!("got {}", x.0); }); g(); println!("after");
    let d3 = D("three".to_string());
    { let _g: Box<dyn FnOnce()> = Box::new(move || { let x = d3; println!("never {}", x.0); }); println!("not called"); }
    let base = 10;
    let b = Btn { label: "ok".into(), click: Some(Box::new(move |s| s.len() + base)), pre: |x| x * 3 };
    if let Some(c) = &b.click { println!("{} {} {}", b.label, c("abc"), (b.pre)(5)); }
    let n = Btn { label: "no".into(), click: None, pre: |x| x }; println!("{} {}", n.click.is_none(), (n.pre)(1));
    let name = String::from("lazy"); let mut l = Lazy::new(move || name.clone() + "!"); println!("{}", l.get()); println!("{}", l.get().len());
    let t = Tree { n: 1, kids: vec![Tree { n: 2, kids: vec![Tree { n: 3, kids: vec![] }] }, Tree { n: 4, kids: vec![] }] };
    let pad = "-".to_string();
    walk(&t, 0, &|t, d| println!("{}{}", pad, t.n + d as i64));
    let mut sum = 0; walk_mut(&t, &mut |n| sum += n); println!("{}", sum);
    let mut tries = Vec::new();
    let r: Result<i64, String> = retry(3, &mut |n| { tries.push(n); if n == 1 { Ok(n * 100) } else { Err(format!("bad {}", n)) } });
    println!("{:?} {:?}", r, tries); println!("{}", fact(3));
    println!("{} {}", pick(true)(1), pick(false)(1));
    for (n, f) in table() { println!("{} {}", n, f(7, 3)); }
    println!("{}", curry(1)(2)(3));
    let bf = boxed(|x| x * x); println!("{} {}", apply(&bf), apply(|x| bf(x) + 1));
    let mut hs: Map<String, Vec<Box<dyn FnMut(&str) -> bool>>> = Map::new();
    let mut seen = 0;
    hs.entry("a".to_string()).or_insert_with(Vec::new).push(Box::new(move |s| { seen += s.len(); seen > 3 }));
    for w in ["ab", "cd", "e"] { if let Some(v) = hs.get_mut("a") { for h in v.iter_mut() { println!("{}", h(w)); } } }
    let words = vec!["x".to_string(), "y".to_string()];
    let look = |i: usize| words[i].clone(); let show = |i| format!("<{}>", look(i)); println!("{}{}", show(0), show(1));
    let fs: Vec<Box<dyn Fn(i64) -> i64>> = vec![Box::new(|x| x + 1), Box::new(|x| x * 10), Box::new(i64::abs)];
    println!("{}", fs.iter().fold(-3, |a, f| f(a)));
    let mut k = 0; let mut bump = || { k += 1; k }; bump(); bump(); println!("{}", k);
}
