use std::sync::{Arc, Mutex, MutexGuard}; use std::ops::Deref;
struct State<'a, T>(&'a T); impl<'a, T> Deref for State<'a, T> { type Target = T; fn deref(&self) -> &T { self.0 } }
fn inner<'a>(s: &'a State<'_, Arc<Mutex<Vec<i32>>>>) -> &'a Arc<Mutex<Vec<i32>>> { s }
fn len(m: &Mutex<Vec<i32>>) -> usize { m.lock().unwrap().len() }
fn main() { let m = Arc::new(Mutex::new(vec![1])); inner(&State(&m)).lock().unwrap().push(2); println!("{}", len(&m)); let g: MutexGuard<Vec<i32>> = m.lock().unwrap(); println!("{:?}", *g); }
