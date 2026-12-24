// CL4005
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn mk() -> H<'static> { let s = String::from(" ab "); H { t: s.trim() } } fn main() { println!("{}", mk().t); }
