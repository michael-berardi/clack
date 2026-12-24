// CL4004
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn main() { let mut s = String::from(" ab "); let h = H { t: s.trim() }; s.clear(); println!("{}", h.t); }
