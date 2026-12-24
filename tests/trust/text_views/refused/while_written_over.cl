// CL4004
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn main() { let mut s = String::from("a=b"); let t = s.trim(); s = String::from("other"); println!("{}{}", t, s); }
