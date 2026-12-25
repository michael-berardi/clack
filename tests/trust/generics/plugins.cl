trait Plugin { fn name(&self) -> &str; fn run(&mut self, x: i64) -> i64; fn twice(&mut self, x: i64) -> i64 { let a = self.run(x); self.run(a) } }
struct AddN { n: i64 } struct Count { calls: i64, label: String }
impl Plugin for AddN { fn name(&self) -> &str { "add" } fn run(&mut self, x: i64) -> i64 { x + self.n } }
impl Plugin for Count { fn name(&self) -> &str { &self.label } fn run(&mut self, x: i64) -> i64 { self.calls += 1; x * self.calls } }
struct Host { plugins: Vec<Box<dyn Plugin>>, last: Option<Box<dyn Plugin>> }
impl Host {
    fn add(&mut self, p: Box<dyn Plugin>) { self.plugins.push(p); }
    fn run(&mut self, x: i64) -> i64 { let mut v = x; for p in self.plugins.iter_mut() { v = p.twice(v); } v }
    fn names(&self) -> String { let mut s = String::new(); for p in &self.plugins { s.push_str(p.name()); s.push(','); } s }
}
fn drive(p: &mut dyn Plugin) -> i64 { p.run(10) }
fn make(which: i64) -> Box<dyn Plugin> { if which == 0 { Box::new(AddN { n: 5 }) } else { Box::new(Count { calls: 0, label: "cnt".to_string() }) } }
fn inc(x: i64) -> i64 { x + 1 }
fn compose<A, B, C>(f: impl Fn(A) -> B, g: impl Fn(B) -> C, x: A) -> C { g(f(x)) }
fn show(x: i64) -> String { format!("s{}", x) }
fn main() {
    let mut h = Host { plugins: Vec::new(), last: None }; h.add(Box::new(AddN { n: 1 })); h.add(make(1)); h.add(make(0));
    println!("{} {}", h.run(3), h.names()); h.last = Some(make(1));
    if let Some(l) = &h.last { println!("{}", l.name()); }
    let mut a = AddN { n: 7 }; println!("{} {}", drive(&mut a), drive(h.plugins[0].as_mut()));
    println!("{}", compose(inc, show, 4));
    let mut m: Map<String, Box<dyn Plugin>> = Map::new(); m.insert("k".to_string(), make(0));
    println!("{}", m.len());
}
