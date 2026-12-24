// CL4004
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn main() { let s = String::from(" ab "); let h = K::A(&s[1..]); eat(s); if let K::A(t) = h { println!("{}", t); } }
