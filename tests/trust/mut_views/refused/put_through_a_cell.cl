// CL4005
// rustc: error[E0597]
use std::cell::RefCell;
struct E<'a> { m: &'a RefCell<Vec<Box<dyn Fn() -> usize + 'a>>>, k: Box<dyn Fn() -> usize + 'a> }
fn put<'a>(e: E<'a>) { e.m.borrow_mut().push(e.k); }
fn main() { let o: RefCell<Vec<Box<dyn Fn() -> usize>>> = RefCell::new(Vec::new());
    { let n = vec![1, 2]; let k: Box<dyn Fn() -> usize> = Box::new(|| n.len()); put(E { m: &o, k }); }
    println!("{}", o.borrow()[0]()); }
