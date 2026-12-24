// CL4005
struct K<'a> { fs: std::cell::RefCell<Vec<Box<dyn Fn() + 'a>>> } impl<'a> K<'a> { fn add<F: Fn() + 'a>(&self, f: F) { self.fs.borrow_mut().push(Box::new(f)); } } fn main() { let k = K { fs: Default::default() }; for i in 0..3 { k.add(|| println!("{}", i)); } for f in k.fs.borrow().iter() { f(); } }
