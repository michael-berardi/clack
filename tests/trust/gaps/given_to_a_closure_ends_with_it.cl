use std::rc::Rc;
use std::sync::{Mutex, MutexGuard};
struct D(i32);
impl Drop for D { fn drop(&mut self) { println!("drop {}", self.0); } }
fn main() {
    let m = Mutex::new(1); let a = Rc::new(1);
    let add = |mut g: MutexGuard<i32>| { *g += 1; *g };
    println!("{} {}", add(m.lock().unwrap()), m.lock().unwrap());
    let count = |r| Rc::strong_count(&r);
    println!("{} {}", count(a.clone()), Rc::strong_count(&a));
    let one = |d: D| d.0 + 1; let text = |d: D, s: &str| format!("{}{}", s, d.0); let none = |d: D| { println!("in {}", d.0); };
    println!("{} {}", one(D(1)), { println!("mid"); 5 });
    println!("{}", text(D(2), "x"));
    none(D(3));
    println!("end");
}
