// CL4005
use std::collections::BTreeMap; use std::cell::RefCell;
fn main() { let m: RefCell<BTreeMap<&str, i32>> = RefCell::new(BTreeMap::new()); { let s = String::from("a"); let mut g = m.borrow_mut(); let e = g.entry(s.as_str()); e.or_default(); } println!("{}", m.borrow().len()); }
