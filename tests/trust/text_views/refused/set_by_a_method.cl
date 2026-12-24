// CL4005
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  impl<'a> H<'a> { fn set(&mut self, t: &'a str) { self.t = t; } } fn main() { let mut h = H { t: "" }; { let s = String::from("abc"); h.set(&s[1..]); } println!("{}", h.t); }
