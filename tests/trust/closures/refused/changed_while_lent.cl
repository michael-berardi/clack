// CL4004
fn main() { let mut n = 1; let f: Box<dyn Fn() -> i64> = Box::new(|| n + 1); n = 5; println!("{} {}", f(), n); }
