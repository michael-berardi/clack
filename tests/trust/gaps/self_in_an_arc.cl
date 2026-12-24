use std::rc::Rc;
use std::sync::Arc;
struct C { n: i32 }
impl Drop for C { fn drop(&mut self) { println!("drop {}", self.n); } }
impl C {
    fn a(self: Arc<Self>) -> i32 { self.n }
    fn b(self: &Arc<Self>) -> i32 { self.n + Arc::strong_count(self) as i32 }
    fn c(self: Box<Self>) -> i32 { self.n }
    fn d(self: Rc<Self>, k: i32) -> Box<dyn Fn(i32) -> i32> { Box::new(move |i| self.n + k + i) }
    fn e(self: Arc<Self>) -> i32 { let me = Arc::clone(&self); std::thread::spawn(move || me.n * 2).join().unwrap() + self.b() }
    fn f(self: &Arc<Self>) -> Arc<Self> { self.clone() }
}
trait Run { fn run(self: Arc<Self>) -> String; }
impl Run for C { fn run(self: Arc<Self>) -> String { format!("run {}", self.n) } }
fn main() {
    let c = Arc::new(C { n: 3 });
    println!("{}", c.clone().a());
    println!("{}", c.b());
    println!("{}", C { n: 0 }.n);
    println!("{}", Box::new(C { n: 9 }).c());
    println!("{}", Rc::new(C { n: 5 }).d(1)(2));
    println!("{}", c.clone().e());
    println!("{}", c.f().f().n);
    println!("{}", C::a(c.clone()));
    println!("{}", c.clone().run());
    println!("{}", Arc::strong_count(&c));
}
