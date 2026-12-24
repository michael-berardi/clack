// CL4004
struct W<T> { v: Vec<T> } impl<T> W<T> { fn take(&mut self) -> Option<T> { self.v.pop() } } fn main() { let mut a = vec!["one long enough text".to_string()]; let mut w = W { v: a.iter().collect::<Vec<&String>>() }; let x = w.take().unwrap(); a.clear(); println!("{}", x); }
#[allow(dead_code)]
fn same<T: Clone>(x: &T) -> T { x.clone() }
