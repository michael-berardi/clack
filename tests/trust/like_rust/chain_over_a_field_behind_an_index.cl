use std::{cell::RefCell, collections::HashMap, rc::Rc};
struct D(i64); impl Drop for D { fn drop(&mut self) { println!("d{}", self.0); } } struct U { timed: Vec<D>, names: Vec<String> }
fn make(n: i64) -> U { U { timed: vec![D(n), D(n + 1)], names: vec![format!("n{n}")] } }
fn main() { let c = RefCell::new(make(1)); println!("{}", c.borrow().timed.iter().map(|d| d.0).sum::<i64>()); println!("{}", make(5).timed.iter().map(|d| d.0).sum::<i64>());
  let r = Rc::new(make(8)); println!("{:?}", r.names.iter().map(|s| s.len()).collect::<Vec<_>>()); let m: HashMap<String, U> = HashMap::from([("a".into(), make(3))]);
  let names: Vec<&String> = m["a"].names.iter().filter(|n| n.len() > 1).collect(); println!("{names:?} {}", m["a"].timed.iter().rev().map(|d| d.0.to_string()).collect::<Vec<_>>().join(",")); c.borrow_mut().timed.pop(); println!("{}", c.borrow().timed.iter().count()); }
