use std::fmt::{self, Debug, Display};
#[derive(Debug, Clone, PartialEq)]
enum Tree<K, V> { Leaf, Node(Box<Tree<K, V>>, K, V, Box<Tree<K, V>>) }
impl<K: Ord + Clone, V: Clone> Tree<K, V> {
    fn new() -> Self { Tree::Leaf }
    fn insert(self, k: K, v: V) -> Self {
        match self {
            Tree::Leaf => Tree::Node(Box::new(Tree::Leaf), k, v, Box::new(Tree::Leaf)),
            Tree::Node(l, k2, v2, r) => {
                if k < k2 { Tree::Node(Box::new(l.insert(k, v)), k2, v2, r) } else if k > k2 { Tree::Node(l, k2, v2, Box::new(r.insert(k, v))) } else { Tree::Node(l, k2, v, r) }
            }
        }
    }
    fn get(&self, k: &K) -> Option<&V> {
        match self { Tree::Leaf => None, Tree::Node(l, k2, v, r) => if k < k2 { l.get(k) } else if k > k2 { r.get(k) } else { Some(v) } }
    }
    fn walk(&self, out: &mut Vec<(K, V)>) { if let Tree::Node(l, k, v, r) = self { l.walk(out); out.push((k.clone(), v.clone())); r.walk(out); } }
}
#[derive(Debug)]
enum AppError { Io(String), Parse(std::num::ParseIntError), Other { code: i32 } }
impl Display for AppError { fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result { match self { AppError::Io(s) => write!(f, "io: {s}"), AppError::Parse(e) => write!(f, "parse: {}", e), AppError::Other { code } => write!(f, "code {code}") } } }
impl std::error::Error for AppError {}
impl From<std::num::ParseIntError> for AppError { fn from(e: std::num::ParseIntError) -> Self { AppError::Parse(e) } }
fn parse(s: &str) -> Result<i32, AppError> { if s.is_empty() { return Err(AppError::Io("empty".to_string())); } let n: i32 = s.trim().parse()?; if n < 0 { Err(AppError::Other { code: n }) } else { Ok(n) } }
fn any(s: &str) -> Result<i32, Box<dyn std::error::Error>> { let n = parse(s)?; if n == 7 { return Err("seven".into()); } Ok(n) }
struct Cache<V> { m: Map<String, V>, hits: u32 }
impl<V: Clone + Debug> Cache<V> { fn new() -> Self { Cache { m: Map::new(), hits: 0 } } fn put(&mut self, k: &str, v: V) -> Option<V> { let old = match self.m.get(k) { Some(x) => Some(x.clone()), None => None }; self.m.insert(k.to_string(), v); old } fn get(&mut self, k: &str) -> Option<V> { let r = match self.m.get(k) { Some(x) => Some(x.clone()), None => None }; if r.is_some() { self.hits += 1; } r } }
trait Plugin { fn name(&self) -> &str; fn run(&mut self, x: i64) -> i64; fn boxed(self) -> Box<dyn Plugin> where Self: Sized + 'static { Box::new(self) } }
struct AddN { n: i64, calls: u32 } struct MulN(i64);
impl Plugin for AddN { fn name(&self) -> &str { "add" } fn run(&mut self, x: i64) -> i64 { self.calls += 1; x + self.n * self.calls as i64 } }
impl Plugin for MulN { fn name(&self) -> &str { "mul" } fn run(&mut self, x: i64) -> i64 { x * self.0 } }
struct Chain { all: Vec<Box<dyn Plugin>> }
impl Chain { fn with(mut self, p: impl Plugin + 'static) -> Self { self.all.push(p.boxed()); self } fn run(&mut self, x: i64) -> i64 { let mut x = x; for p in &mut self.all { x = p.run(x); } x } fn names(&self) -> String { let mut s = String::new(); for p in &self.all { if !s.is_empty() { s.push_str(","); } s.push_str(p.name()); } s } }
fn main() {
    let mut t = Tree::new(); for (k, v) in [(5, "five"), (2, "two"), (8, "eight"), (2, "zwei")] { t = t.insert(k, v.to_string()); }
    println!("{:?} {:?}", t.get(&2), t.get(&9)); let mut o = Vec::new(); t.walk(&mut o); println!("{:?}", o); println!("{}", t.clone() == t);
    for s in ["4", "", "x", "-3", "7", "99999999999"] { match any(s) { Ok(n) => println!("ok {n}"), Err(e) => println!("err {e}") } } println!("{:?}", parse("q"));
    let mut c: Cache<Vec<i64>> = Cache::new(); println!("{:?} {:?} {:?} {:?} {}", c.put("a", vec![1]), c.put("a", vec![2]), c.get("a"), c.get("b"), c.hits);
    let mut ch = Chain { all: Vec::new() }.with(AddN { n: 1, calls: 0 }).with(MulN(3)); println!("{} {} {}", ch.run(1), ch.run(1), ch.names());
}
