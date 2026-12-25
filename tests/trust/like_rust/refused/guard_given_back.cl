// CL4005
use std::sync::Mutex; fn f<'a>() -> std::sync::MutexGuard<'a, i32> { let m = Mutex::new(1); let g = m.lock().unwrap(); g } fn main() { println!("{}", *f()); }
