use std::cell::{Cell, RefCell};
use std::collections::HashMap;
use std::thread;

struct Loud(String);
impl Drop for Loud { fn drop(&mut self) { println!("drop {}", self.0); } }

thread_local! {
    static COUNT: Cell<u32> = Cell::new(1);
    static NAMES: RefCell<Vec<String>> = RefCell::new(vec!["first".to_string()]);
    pub static SEEN: RefCell<HashMap<String, u32>> = RefCell::new(HashMap::new());
    static CONST: Cell<i64> = const { Cell::new(7) };
    static LOUD: RefCell<Option<Loud>> = RefCell::new(None)
}
thread_local!(static ONE: RefCell<String> = RefCell::new(String::from("one")));

fn next() -> u32 { COUNT.with(|c| { let n = c.get(); c.set(n + 1); n }) }
fn remember(s: &str) -> u32 {
    SEEN.with(|m| { let mut m = m.borrow_mut(); let n = m.entry(s.to_string()).or_insert(0); *n += 1; *n })
}

fn main() {
    println!("{} {} {}", next(), next(), next());
    COUNT.set(40);
    println!("{} {}", COUNT.get(), COUNT.replace(50));
    println!("{}", COUNT.take());
    NAMES.with(|n| n.borrow_mut().push("second".to_string()));
    NAMES.with_borrow_mut(|n| n.push(String::from("third")));
    println!("{}", NAMES.with_borrow(|n| n.join(",")));
    remember("a"); remember("b"); println!("{}", remember("a"));
    let t = thread::spawn(|| {
        next(); 
        NAMES.with_borrow_mut(|n| n.push(String::from("other")));
        LOUD.with(|l| *l.borrow_mut() = Some(Loud("in thread".to_string())));
        let all = NAMES.with(|n| n.borrow().len());
        println!("thread {} {} {}", next(), all, remember("a"));
        all
    });
    println!("joined {}", t.join().unwrap());
    println!("{:?} {}", NAMES.take(), CONST.get());
    ONE.with(|o| o.borrow_mut().push_str(" more"));
    println!("{}", ONE.with(|o| o.borrow().clone()));
    let old = ONE.replace("new".to_string());
    println!("{old} {}", ONE.with_borrow(|s| s.len()));
    ONE.set("x".to_string());
    println!("{}", ONE.take());
}
