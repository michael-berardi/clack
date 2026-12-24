// CL4005
fn keep(r: &'static str) { std::thread::spawn(move || println!("{r}")); }
fn made<'a>(r: &'a str) -> Box<dyn Fn() + 'a> { Box::new(move || keep(r)) }
fn main() { made("lit")(); let s = String::from("a"); made(&s)(); }
