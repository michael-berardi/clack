// CL4003
fn main() { let s = String::from("abc"); let f: Box<dyn Fn() -> usize> = Box::new(move || s.len()); println!("{} {}", f(), s); }
