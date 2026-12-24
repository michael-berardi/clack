// CL4005
use std::cell::Cell;
const X: Cell<i32> = Cell::new(1);
fn f() -> &'static Cell<i32> { &X }
fn main() { f().set(2); println!("{:?}", f().get()); }
