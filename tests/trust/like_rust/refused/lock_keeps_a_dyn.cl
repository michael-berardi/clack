// CL4005
use std::cell::RefCell;
trait T { fn n(&self) -> i32; } struct A { n: i32 } impl T for A { fn n(&self) -> i32 { self.n } } struct Q { a: A }
fn main() {
    let seen: RefCell<Vec<&dyn T>> = RefCell::new(Vec::new());
    { let q = Q { a: A { n: 1 } }; seen.borrow_mut().push(&q.a); }
    println!("{}", seen.borrow()[0].n());
}
