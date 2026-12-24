use std::cell::RefCell;
fn a() {}
fn w<T, R>(x: &T, f: impl FnOnce(&T) -> R) -> R { f(x) }
fn main() {
    let v = { a(); };
    let _same = v;
    let mut n = 1;
    let set = n = 2;
    let _set = set;
    let done = while n < 5 { n += 1; };
    let _done = done;
    let _loop = loop { break; };
    let list = RefCell::new(vec![1]);
    w(&list, |l| { l.borrow_mut().push(n); });
    let text = RefCell::new(String::from("a"));
    w(&text, |t| t.borrow_mut().push_str("b"));
    w(&text, |t| t.borrow_mut().push('c'));
    println!("{:?} {}", list.borrow(), text.borrow());
}
