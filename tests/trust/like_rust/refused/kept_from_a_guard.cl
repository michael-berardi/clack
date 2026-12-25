// CL4005
use std::sync::Mutex;
const F: &str = "none";
fn f(m: &Mutex<Vec<String>>) -> Result<&str, String> { let s = m.lock().unwrap().first().ok_or(F)?.as_str(); Ok(s) }
fn main() { println!("{:?}", f(&Mutex::new(vec![]))); }
