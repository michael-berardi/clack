use std::cell::RefCell; use std::sync::Mutex;
#[derive(Default, Debug)] struct S { a: Option<String>, m: Option<i64> }
fn main() { let r = RefCell::new(Some(5)); println!("{:?}", r.borrow_mut().replace(7)); { let mut g = r.borrow_mut(); println!("{:?}", g.replace(8)); println!("{}", g.insert(9)); *g = None; *g.get_or_insert(4) += 1; println!("{:?}", g.get_or_insert_with(|| 3)); }
 let m = Mutex::new(S::default()); println!("{:?}", m.lock().unwrap().a.replace("x".into())); println!("{:?} {:?}", m.lock().unwrap().m.insert(3), m); let mut g = m.lock().unwrap(); println!("{:?} {:?}", g.a.replace("y".into()), g.m.get_or_insert(4)); println!("{:?}", r); }
