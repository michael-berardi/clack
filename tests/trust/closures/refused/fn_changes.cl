// CL3003
fn take(f: Box<dyn Fn()>) { f(); }
fn main() { let mut n = 0; take(Box::new(move || n += 1)); }
