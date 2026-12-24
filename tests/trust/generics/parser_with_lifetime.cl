struct Parser<'a> { src: &'a str, pos: usize }
impl<'a> Parser<'a> {
    fn new(src: &'a str) -> Self { Parser { src, pos: 0 } }
    fn rest(&self) -> usize { self.src.len() - self.pos }
    fn step(&mut self) -> bool { if self.pos < self.src.len() { self.pos += 1; true } else { false } }
}
struct Pair<A, B = i64> { a: A, b: B }
impl<A: Clone, B> Pair<A, B> { fn first(&self) -> A { self.a.clone() } fn swap(self) -> Pair<B, A> { Pair { a: self.b, b: self.a } } }
impl Pair<i64, i64> { fn total(&self) -> i64 { self.a + self.b } }
struct Tree<T> { left: Option<Box<Tree<T>>>, val: T, right: Option<Box<Tree<T>>> }
impl<T: PartialOrd + Copy> Tree<T> {
    fn leaf(v: T) -> Self { Tree { left: None, val: v, right: None } }
    fn insert(&mut self, v: T) {
        if v < self.val { match &mut self.left { Some(l) => l.insert(v), None => { self.left = Some(Box::new(Tree::leaf(v))); } } }
        else { match &mut self.right { Some(r) => r.insert(v), None => { self.right = Some(Box::new(Tree::leaf(v))); } } }
    }
    fn walk(&self, out: &mut Vec<T>) {
        if let Some(l) = &self.left { l.walk(out); }
        out.push(self.val);
        if let Some(r) = &self.right { r.walk(out); }
    }
}
trait Store { type Key; type Val; fn put(&mut self, k: Self::Key, v: Self::Val); fn count(&self) -> usize; }
struct ListStore<V> { items: Vec<(i64, V)> }
impl<V> Store for ListStore<V> { type Key = i64; type Val = V; fn put(&mut self, k: i64, v: V) { self.items.push((k, v)); } fn count(&self) -> usize { self.items.len() } }
fn fill<S>(s: &mut S, k: S::Key, v: S::Val) -> usize where S: Store { s.put(k, v); s.count() }
trait Convert<T> { fn convert(&self) -> T; }
impl Convert<String> for i64 { fn convert(&self) -> String { format!("n{}", self) } }
impl Convert<bool> for i64 { fn convert(&self) -> bool { *self != 0 } }
trait Len { fn length(&self) -> usize; }
impl<T> Len for Vec<T> { fn length(&self) -> usize { self.len() } }
impl Len for String { fn length(&self) -> usize { self.len() + 100 } }
fn longest<'a, T: Len>(a: &'a T, b: &'a T) -> &'a T { if a.length() >= b.length() { a } else { b } }
fn opt_or<T>(o: Option<T>, d: T) -> T { match o { Some(x) => x, None => d } }
fn main() {
    let mut p = Parser::new("héy"); while p.step() {} println!("{}", p.rest());
    let q = Pair { a: "x".to_string(), b: 2 }; println!("{}", q.first()); let r = q.swap(); println!("{} {}", r.a, r.b);
    println!("{}", Pair { a: 3, b: 4 }.total());
    let mut t = Tree::leaf(5); for v in [3, 8, 1, 4, 9] { t.insert(v); } let mut out = Vec::new(); t.walk(&mut out); println!("{:?}", out);
    let mut s = ListStore { items: Vec::new() }; println!("{} {}", fill(&mut s, 1, "a".to_string()), fill(&mut s, 2, "b".to_string()));
    let c: String = 5.convert(); let d: bool = 0.convert(); println!("{} {}", c, d);
    println!("{} {}", vec![1, 2].length(), longest(&"ab".to_string(), &"c".to_string()));
    println!("{} {}", opt_or(None, 3), opt_or(Some("z"), "y"));
}
