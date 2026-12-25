// CL3003
fn keep<F: Fn() -> String + 'static>(f: F) -> Box<dyn Fn() -> String> { Box::new(f) }
fn main() { let s = String::from("a"); let f = keep(move || s); println!("{}", f()); }
