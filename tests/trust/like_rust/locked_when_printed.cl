use std::sync::{Arc, Mutex, RwLock};
#[derive(Debug)] struct W { m: Mutex<Vec<i64>>, r: RwLock<Option<String>> }
fn main() { let w = W { m: Mutex::new(vec![1]), r: RwLock::new(Some("a".into())) }; println!("{:?}", w); println!("{:#?}", w); { let g = w.m.lock().unwrap(); let h = w.r.write().unwrap(); println!("{:?} {:?} {:?}", w, g, h); println!("{:#?}", w); } { let h = w.r.read().unwrap(); println!("{:?} {:?}", w, h); }
 let a = Arc::new(Mutex::new(5)); let b = a.clone(); let _ = std::thread::spawn(move || { let _g = b.lock().unwrap(); panic!("x"); }).join(); println!("{:?}", a); *w.m.lock().unwrap() = vec![]; println!("{:?}", w.m); }
