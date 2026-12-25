use std::cell::RefCell;
struct L(&'static str);
impl Drop for L { fn drop(&mut self) { println!("drop {}", self.0); B.with(|b| b.borrow_mut().push(self.0.to_string())); println!("{}", B.with(|b| b.borrow().len())); } }
thread_local! { static A: RefCell<Option<L>> = RefCell::new(None); static B: RefCell<Vec<String>> = RefCell::new(vec![]); }
fn main() { for i in 0..3 { let n = std::thread::spawn(move || { A.with(|a| *a.borrow_mut() = Some(L("one"))); i }).join().unwrap(); println!("{n}"); } }
