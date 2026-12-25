// CL4005
use std::sync::Mutex; fn put<'a>(k: &Mutex<Vec<&'a str>>, s: &'a str) { k.lock().unwrap().push(s); } fn main() { let k = Mutex::new(vec![]); { let s = "x".to_string(); put(&k, &s); } println!("{:?}", k.lock().unwrap()); }
