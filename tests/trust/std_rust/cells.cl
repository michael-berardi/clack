use std::cell::{Cell, RefCell};
use std::collections::HashMap;
use std::rc::Rc;
use std::sync::LazyLock;

static WORDS: LazyLock<Vec<String>> = LazyLock::new(|| { println!("words"); vec!["a".to_string(), "b".to_string()] });
static TABLE: LazyLock<HashMap<&'static str, i64>> = LazyLock::new(table);
static LIMIT: LazyLock<usize> = LazyLock::new(|| WORDS.len() * 10);

fn table() -> HashMap<&'static str, i64> { let mut m = HashMap::new(); m.insert("one", 1); m.insert("two", 2); m }

struct Counter { n: Cell<u32>, log: RefCell<Vec<String>> }
impl Counter {
    fn hit(&self, s: &str) -> u32 { self.n.set(self.n.get() + 1); self.log.borrow_mut().push(s.to_string()); self.n.get() }
}
#[derive(Debug, Default, Clone, PartialEq)]
struct State { name: String, seen: Vec<i64> }

fn main() {
    println!("start");
    println!("{} {}", WORDS.len(), WORDS[1]);
    println!("{:?} {}", TABLE.get("two"), TABLE.contains_key("three"));
    println!("{}", *LIMIT + 1);
    for w in WORDS.iter() { println!("{}", w); }
    let c = Counter { n: Cell::new(0), log: RefCell::new(Vec::new()) };
    c.hit("x"); println!("{} {:?} {}", c.hit("y"), c.log.borrow(), c.log.borrow().len());
    let s = Rc::new(RefCell::new(State::default()));
    let t = Rc::clone(&s);
    t.borrow_mut().name = "new".to_string();
    { let mut b = s.borrow_mut(); b.seen.push(3); b.seen.push(4); println!("{}", t.try_borrow().is_err()); }
    println!("{:?} {} {}", s.borrow(), t.borrow().seen[1], Rc::strong_count(&s));
    let was = s.replace(State { name: "z".to_string(), seen: vec![] });
    println!("{:?} {:?}", was, s);
    let k = Cell::new(5); println!("{} {} {:?}", k.replace(6), k.get(), k);
    let o: RefCell<Option<String>> = RefCell::new(Some("in".to_string()));
    let got = o.borrow_mut().take(); println!("{:?} {:?}", got, o.borrow());
    let one = s.borrow(); println!("{} {}", s.try_borrow().is_ok(), s.try_borrow_mut().is_err()); drop(one);
    println!("{}", s.try_borrow_mut().is_ok());
    println!("{}", Rc::try_unwrap(t).is_err());
}
