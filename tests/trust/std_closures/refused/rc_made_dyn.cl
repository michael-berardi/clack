// CL3003 An `Rc<T>` that is there already does not become an `Rc<dyn Trait>`; one that is made for it does
use std::rc::Rc;
trait Shape { fn area(&self) -> i32; }
struct Square(i32);
impl Shape for Square { fn area(&self) -> i32 { self.0 * self.0 } }
fn show(s: Rc<dyn Shape>) { println!("{}", s.area()); }
fn main() {
    let s = Rc::new(Square(2));
    show(s.clone());
}
