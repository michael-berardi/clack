mod x { pub use std::cmp::Ordering; pub use std::sync::Arc; pub use std::collections::HashMap; pub use std::sync::Mutex; pub use std::rc::Rc; pub use std::fmt; pub use std::sync::mpsc; }
struct A(i32); impl x::fmt::Display for A { fn fmt(&self, f: &mut x::fmt::Formatter) -> x::fmt::Result { write!(f, "A{}", self.0) } }
fn lock(m: &x::Arc<x::Mutex<i32>>) -> i32 { *m.lock().unwrap() }
fn main() {
    println!("{:?}", 1.cmp(&2) == x::Ordering::Less); println!("{}", lock(&x::Arc::new(x::Mutex::new(4)))); println!("{}", A(3));
    let mut m: x::HashMap<i32, i32> = x::HashMap::new(); m.insert(1, 2); println!("{m:?}"); let r = x::Rc::new(5); println!("{}", x::Rc::strong_count(&r));
    let (tx, rx) = x::mpsc::channel(); tx.send(3).unwrap(); println!("{}", rx.recv().unwrap());
}
