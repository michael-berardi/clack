// CL4005
use std::cell::Cell; fn main() { let c: Cell<Option<&i32>> = Cell::new(None); { let n = 5; c.set(Some(&n)); } println!("{:?}", c.get()); }
