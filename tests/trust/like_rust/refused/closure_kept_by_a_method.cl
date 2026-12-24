// CL4005
struct K<'a> { fs: std::cell::RefCell<Vec<Box<dyn Fn() + 'a>>> } impl<'a> K<'a> { fn add<F: Fn() + 'a>(&self, f: F) { self.fs.borrow_mut().push(Box::new(f)); } } fn run<'a, R>(f: impl FnOnce(&K<'a>) -> R) -> R { let k = K { fs: Default::default() }; let r = f(&k); for f in k.fs.borrow().iter() { f(); } r } fn main() { run(|k| { let w = vec![1]; k.add(|| println!("{:?}", w)); }); }
