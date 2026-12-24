// CL4005
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn mk(s: String) -> Option<&'static str> { Some(&s[1..]) } fn main() { println!("{:?}", mk(String::from("abc"))); }
