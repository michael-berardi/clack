// CL4005
fn make() -> Box<dyn Fn() -> usize> { let s = String::from("a"); Box::new(|| s.len()) }
fn main() { println!("{}", make()()); }
