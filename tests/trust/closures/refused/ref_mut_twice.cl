// CL4004
fn main() { let mut n = 0; let mut a: Box<dyn FnMut()> = Box::new(|| n += 1); let mut b: Box<dyn FnMut()> = Box::new(|| n += 2); a(); b(); println!("{}", n); }
