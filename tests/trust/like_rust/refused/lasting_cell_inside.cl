// CL4005
use std::cell::Cell;
struct S { c: Cell<i32> }
const X: S = S { c: Cell::new(1) };
fn f() -> &'static Cell<i32> { &X.c }
fn main() { println!("{:?}", f().get()); }
