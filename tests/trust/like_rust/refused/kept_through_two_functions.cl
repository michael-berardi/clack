// CL4005
use std::cell::RefCell; struct K<'a> { fs: RefCell<Vec<&'a i32>> } fn keep<'a>(k: &K<'a>, a: &'a i32) { k.fs.borrow_mut().push(a); } fn via<'a>(k: &K<'a>, a: &'a i32) { keep(k, a); } fn main() { let k = K { fs: Default::default() }; { let b = 2; via(&k, &b); } println!("{:?}", k.fs.borrow()); }
