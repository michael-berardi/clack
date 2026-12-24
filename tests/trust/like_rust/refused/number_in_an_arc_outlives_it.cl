// CL4005
use std::sync::{Arc, Mutex};
fn main() { let r; { let a: Arc<i64> = Arc::new(3); r = &*a; } println!("{}", r); }
