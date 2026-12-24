use std::cell::RefCell;
#[derive(Debug)] struct O { a: Vec<i64> }
fn main() { let r; let q; let s; let o = O { a: vec![1] }; { let m = RefCell::new(vec![&o, &o, &o]); r = m.borrow_mut().pop(); q = m.borrow()[0]; let g = m.borrow(); s = g.first().copied(); } println!("{:?} {:?} {:?}", r, q, s); }
