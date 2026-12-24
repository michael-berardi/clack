use std::fmt::Display;
trait App: Send + Sized + 'static { type Config: Clone; type Action; const NAME: &'static str; fn new(c: Self::Config) -> Self; fn act(&mut self, a: Self::Action) -> Result<(), String>; }
trait Queries: App { type Q; fn ask(&self, q: Self::Q) -> String; }
struct Todo { items: Vec<String>, max: usize } enum Act { Add(String), Clear }
impl App for Todo { type Config = usize; type Action = Act; const NAME: &'static str = "todo"; fn new(c: usize) -> Self { Todo { items: Vec::new(), max: c } } fn act(&mut self, a: Act) -> Result<(), String> { match a { Act::Add(s) => { if self.items.len() >= self.max { return Err("full".to_string()); } self.items.push(s); } Act::Clear => self.items.clear() } Ok(()) } }
impl Queries for Todo { type Q = usize; fn ask(&self, q: usize) -> String { self.items[q].clone() } }
struct Runtime<A: App> { app: A, log: Vec<String> }
impl<A: App> Runtime<A> { fn start(c: A::Config) -> Self { Runtime { app: A::new(c.clone()), log: vec![A::NAME.to_string()] } } fn send(&mut self, a: A::Action) -> bool { match self.app.act(a) { Ok(()) => true, Err(e) => { self.log.push(e); false } } } }
impl<A: Queries> Runtime<A> { fn query(&self, q: A::Q) -> String { self.app.ask(q) } }
impl<A: App> Drop for Runtime<A> { fn drop(&mut self) { println!("drop {} {:?}", A::NAME, self.log); } }
trait Erased { fn name(&self) -> String; } struct Live<A: App> { r: Runtime<A> } impl<A: App> Erased for Live<A> { fn name(&self) -> String { format!("{}{}", A::NAME, self.r.log.len()) } }
fn label(n: i64) -> impl Display { format!("#{}", n) }
fn upto(n: i64) -> impl Iterator<Item = i64> { Up { at: 0, n } } struct Up { at: i64, n: i64 } impl Iterator for Up { type Item = i64; fn next(&mut self) -> Option<i64> { if self.at < self.n { self.at += 1; Some(self.at) } else { None } } }
fn main() { let mut r: Runtime<Todo> = Runtime::start(1); println!("{} {}", r.send(Act::Add("a".to_string())), r.send(Act::Add("b".to_string()))); println!("{}", r.query(0)); r.send(Act::Clear); println!("{}", r.app.items.len()); let l: Box<dyn Erased> = Box::new(Live { r }); println!("{}", l.name()); println!("{}", label(3)); for x in upto(3) { print!("{} ", x); } println!(); }
