use std::cell::{Cell, RefCell};
thread_local! { static NAME: RefCell<Option<String>> = const { RefCell::new(None) }; static ON: Cell<bool> = const { Cell::new(true) }; }
struct Back(Option<String>);
impl Drop for Back { fn drop(&mut self) { NAME.with(|n| { n.replace(self.0.take()); }); } }
fn under<T>(name: &str, work: impl FnOnce() -> T) -> T { let before = NAME.with(|n| n.replace(Some(name.to_string()))); let _back = Back(before); work() }
fn main() {
    let seen = under("a", || { let inner = under("b", || NAME.with(|n| n.borrow().clone())); (inner, NAME.with(|n| n.borrow().clone())) });
    let was = ON.with(|on| on.replace(false));
    let now = ON.with(|on| on.get());
    println!("{:?} {:?} {} {}", seen, NAME.with(|n| n.borrow().clone()), was, now);
}
