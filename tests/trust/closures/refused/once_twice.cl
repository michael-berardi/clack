// CL4003
fn main() { let s = String::from("abc"); let f: Box<dyn FnOnce() -> String> = Box::new(move || s); println!("{}", f()); println!("{}", f()); }
