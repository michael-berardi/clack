// CL4004
// rustc: error[E0597]
use std::cell::{RefCell, RefMut};
struct G<'a, 'b> { m: RefMut<'b, Vec<&'a i32>>, own: i32 }
struct E<'a, 'b> { g: &'a mut G<'a, 'b> }
fn put<'a, 'b>(e: E<'a, 'b>) { e.g.m.push(&e.g.own); }
fn main() { let o: RefCell<Vec<&i32>> = RefCell::new(Vec::new());
    { let mut g = G { m: o.borrow_mut(), own: 5 }; put(E { g: &mut g }); }
    println!("{}", o.borrow()[0]); }
