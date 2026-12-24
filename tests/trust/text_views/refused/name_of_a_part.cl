// CL4005
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn main() { let r; { let s = String::from(" ab "); let t = s.trim(); r = &t; } println!("{}", r); }
