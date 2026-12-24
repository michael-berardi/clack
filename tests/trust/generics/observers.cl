trait Observer { fn notify(&self, e: &str) -> String; }
struct Logger { prefix: String }
impl Observer for Logger { fn notify(&self, e: &str) -> String { format!("{}:{}", self.prefix, e) } }
struct Subject<'a> { obs: Vec<&'a dyn Observer> }
impl<'a> Subject<'a> { fn new() -> Self { Subject { obs: Vec::new() } } fn attach(&mut self, o: &'a dyn Observer) { self.obs.push(o); } fn fire(&self, e: &str) { for o in &self.obs { println!("{}", o.notify(e)); } for o in self.obs.iter() { println!("{}", o.notify("again")); } } }
trait State { fn next(self: Box<Self>) -> Box<dyn State>; fn name(&self) -> String; }
struct Idle; struct Busy { n: i64 }
impl State for Idle { fn next(self: Box<Self>) -> Box<dyn State> { Box::new(Busy { n: 1 }) } fn name(&self) -> String { "idle".to_string() } }
impl State for Busy { fn next(self: Box<Self>) -> Box<dyn State> { if self.n > 1 { Box::new(Idle) } else { Box::new(Busy { n: self.n + 1 }) } } fn name(&self) -> String { format!("busy{}", self.n) } }
trait Visitor { type Out; fn num(&mut self, n: i64) -> Self::Out; fn add(&mut self, a: Self::Out, b: Self::Out) -> Self::Out; }
enum Ex { Num(i64), Add(Box<Ex>, Box<Ex>) }
impl Ex { fn accept<V: Visitor>(&self, v: &mut V) -> V::Out { match self { Ex::Num(n) => v.num(*n), Ex::Add(a, b) => { let x = a.accept(v); let y = b.accept(v); v.add(x, y) } } } }
struct Eval; struct Show { steps: i64 }
impl Visitor for Eval { type Out = i64; fn num(&mut self, n: i64) -> i64 { n } fn add(&mut self, a: i64, b: i64) -> i64 { a + b } }
impl Visitor for Show { type Out = String; fn num(&mut self, n: i64) -> String { self.steps += 1; n.to_string() } fn add(&mut self, a: String, b: String) -> String { self.steps += 1; format!("({}+{})", a, b) } }
struct Fib { a: i64, b: i64 }
impl Iterator for Fib { type Item = i64; fn next(&mut self) -> Option<Self::Item> { let r = self.a; self.a = self.b; self.b += r; if r > 50 { None } else { Some(r) } } }
struct Take2<I> { it: I, left: i64 }
impl<I: Iterator> Iterator for Take2<I> { type Item = I::Item; fn next(&mut self) -> Option<I::Item> { if self.left == 0 { return None; } self.left -= 1; self.it.next() } }
fn collect_it<I>(mut it: I) -> Vec<I::Item> where I: Iterator { let mut v = Vec::new(); while let Some(x) = it.next() { v.push(x); } v }
struct Bag { v: Vec<String> }
impl IntoIterator for Bag { type Item = String; type IntoIter = std::vec::IntoIter<String>; fn into_iter(self) -> Self::IntoIter { self.v.into_iter() } }
trait Zero { const ZERO: Self; fn is_zero(&self) -> bool; }
impl Zero for i64 { const ZERO: i64 = 0; fn is_zero(&self) -> bool { *self == Self::ZERO } }
impl Zero for f64 { const ZERO: f64 = 0.0; fn is_zero(&self) -> bool { *self == 0.0 } }
fn count_zero<T: Zero>(v: &Vec<T>) -> usize { let mut n = 0; for x in v { if x.is_zero() { n += 1; } } n }
fn main() {
    let a = Logger { prefix: "a".to_string() }; let b = Logger { prefix: "b".to_string() }; let mut s = Subject::new(); s.attach(&a); s.attach(&b); s.fire("go");
    let mut st: Box<dyn State> = Box::new(Idle); for _ in 0..4 { println!("{}", st.name()); st = st.next(); }
    let e = Ex::Add(Box::new(Ex::Num(1)), Box::new(Ex::Add(Box::new(Ex::Num(2)), Box::new(Ex::Num(3))))); let mut sh = Show { steps: 0 };
    println!("{} {} {}", e.accept(&mut Eval), e.accept(&mut sh), sh.steps);
    println!("{:?}", collect_it(Take2 { it: Fib { a: 0, b: 1 }, left: 6 })); let mut t = 0; for x in (Fib { a: 0, b: 1 }) { t += x; } println!("{}", t);
    for s in (Bag { v: vec!["p".to_string(), "q".to_string()] }) { println!("{}", s); }
    println!("{} {}", count_zero(&vec![0, 1, 0]), count_zero(&vec![0.0, 2.0])); println!("{}", i64::ZERO);
}
