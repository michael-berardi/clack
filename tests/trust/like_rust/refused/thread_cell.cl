// CL3003
use std::cell::Cell; use std::sync::Arc; struct U { k: Vec<Option<Cell<i32>>> } fn main() { let u = Arc::new(U { k: vec![Some(Cell::new(1))] }); let v = u.clone(); std::thread::Builder::new().spawn(move || v.k.len()).unwrap().join().unwrap(); println!("{}", u.k.len()); }
