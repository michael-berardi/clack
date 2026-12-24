use std::cell::{Cell, RefCell};
use std::rc::Rc;
#[derive(Debug, Clone, Default)]
struct Config { name: String, sizes: Vec<u32> }
#[derive(Debug, Clone, Copy, PartialEq)]
enum Mode { Slow, Fast(u8) }
mod log {
    use std::cell::RefCell;
    thread_local! {
        pub static LINES: RefCell<Vec<String>> = const { RefCell::new(Vec::new()) };
        pub(crate) static DEPTH: std::cell::Cell<usize> = std::cell::Cell::new(0);
    }
    pub fn add(s: &str) { let d = DEPTH.get(); LINES.with(|l| l.borrow_mut().push(format!("{}{}", " ".repeat(d), s))); }
}
thread_local! {
    static CONFIG: RefCell<Config> = RefCell::new(Config { name: "x".into(), sizes: vec![1, 2] });
    static MODE: Cell<Mode> = Cell::new(Mode::Slow);
    static SHARED: Rc<Cell<i32>> = Rc::new(Cell::new(3));
    static PLAIN: String = make();
    static LAST: RefCell<Option<Box<dyn Fn(i32) -> i32>>> = RefCell::new(None);
}
fn make() -> String { println!("made"); "plain".to_string() }
struct Guard;
impl Guard { fn new() -> Guard { log::DEPTH.with(|d| d.set(d.get() + 1)); Guard } }
impl Drop for Guard { fn drop(&mut self) { log::DEPTH.with(|d| d.set(d.get() - 1)); } }
fn count() -> Result<usize, String> { CONFIG.with(|c| { let c = c.borrow(); if c.sizes.is_empty() { return Err("none".to_string()); } Ok(c.sizes.len()) }) }
fn main() {
    println!("{:?}", CONFIG.with(|c| c.borrow().clone()));
    CONFIG.with(|c| { let mut c = c.borrow_mut(); c.sizes.push(9); c.name = "changed".to_string(); });
    CONFIG.with_borrow_mut(|c| c.sizes.retain(|x| *x > 1));
    println!("{:?} {:?}", CONFIG.with_borrow(|c| c.clone()), count());
    MODE.set(Mode::Fast(3)); println!("{:?} {}", MODE.get(), MODE.get() == Mode::Fast(3));
    let s = SHARED.with(|s| s.clone()); s.set(8); println!("{}", SHARED.with(|s| s.get()));
    println!("before"); println!("{} {}", PLAIN.with(|p| p.len()), PLAIN.with(|p| p.to_uppercase()));
    log::add("a"); { let _g = Guard::new(); log::add("b"); { let _h = Guard::new(); log::add("c"); } } log::add("d");
    println!("{}", log::LINES.with(|l| l.borrow().join("|")));
    let all = log::LINES.take(); println!("{} {}", all.len(), log::LINES.with_borrow(|l| l.len()));
    let by = 4; LAST.with(|l| *l.borrow_mut() = Some(Box::new(move |x| x * by)));
    println!("{}", LAST.with(|l| l.borrow().as_ref().map(|f| f(5)).unwrap_or(0)));
    CONFIG.with(|c| c.replace(Config::default())); println!("{:?}", count());
}
