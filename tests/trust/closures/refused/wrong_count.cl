// CL3006
fn main() { let f: Box<dyn Fn(i64) -> i64> = Box::new(|x, y| x + y); println!("{}", f(1)); }
