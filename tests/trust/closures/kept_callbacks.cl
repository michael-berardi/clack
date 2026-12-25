
struct Bus { all: Vec<Box<dyn Fn(&str) -> String>>, one: Option<Box<dyn FnMut(i64)>> }
impl Bus {
    fn new() -> Bus { Bus { all: Vec::new(), one: None } }
    fn on(&mut self, f: Box<dyn Fn(&str) -> String>) { self.all.push(f); }
    fn add<F: Fn(&str) -> String + 'static>(&mut self, f: F) { self.all.push(Box::new(f)); }
    fn say(&self, s: &str) { for f in &self.all { println!("{}", f(s)); } for f in self.all.iter() { println!("{}", (f)(s).len()); } }
}
fn adder(n: i64) -> impl Fn(i64) -> i64 { move |x| x + n }
fn counter() -> impl FnMut() -> i64 { let mut n = 0; move || { n += 1; n } }
fn once(f: Box<dyn FnOnce(i64) -> String>) -> String { f(7) }
fn compose(f: Box<dyn Fn(i64) -> i64>, g: Box<dyn Fn(i64) -> i64>) -> Box<dyn Fn(i64) -> i64> { Box::new(move |x| g(f(x))) }
fn visit(n: i64, f: &mut dyn FnMut(i64)) { if n > 0 { f(n); visit(n - 1, f); } }
fn dbl(x: i64) -> i64 { x * 2 }
fn main() {
    let mut b = Bus::new();
    let pre = String::from("hi ");
    let p2 = pre.clone();
    b.on(Box::new(move |s| format!("{}{}", pre, s)));
    b.add(move |s: &str| { let mut t = p2.clone(); t.push_str(s); t });
    b.add(|s| s.to_uppercase());
    b.say("bob");
    let a = adder(5); println!("{} {}", a(1), a(2));
    let mut c = counter(); c(); println!("{} {}", c(), c());
    let name = String::from("zed");
    println!("{}", once(Box::new(move |n| { let mut s = name; s.push_str(&n.to_string()); s })));
    let f = compose(Box::new(|x| x + 1), Box::new(dbl)); println!("{}", f(4));
    let mut total = 0; let mut seen: Vec<i64> = Vec::new();
    visit(3, &mut |n| { total += n; seen.push(n); });
    println!("{} {:?}", total, seen);
    let mut ops: Map<String, Box<dyn Fn(i64, i64) -> i64>> = Map::new();
    ops.insert("add".to_string(), Box::new(|a, b| a + b));
    ops.insert("mul".to_string(), Box::new(|a, b| a * b));
    if let Some(op) = ops.get("mul") { println!("{}", op(6, 7)); }
    let mut hits = 0;
    b.one = Some(Box::new(|n| println!("got {}", n)));
    if let Some(f) = b.one.as_mut() { f(3); }
    let mut inc = || hits += 1; inc(); inc();
    println!("{}", hits);
    let fs: Vec<Box<dyn Fn() -> usize>> = (0..3usize).map(|i| Box::new(move || i * 10) as Box<dyn Fn() -> usize>).collect();
    println!("{}", fs.iter().map(|f| f()).sum::<usize>());
}
