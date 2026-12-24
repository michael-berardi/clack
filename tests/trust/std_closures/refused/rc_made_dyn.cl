// CL3003 An `Rc<T>` becomes an `Rc<dyn Trait>` only where T has that trait
use std::rc::Rc;
trait Shape { fn area(&self) -> i32; }
struct Square(i32);
fn show(s: Rc<dyn Shape>) { println!("{}", s.area()); }
fn main() { let s = Rc::new(Square(2)); show(s.clone()); }
