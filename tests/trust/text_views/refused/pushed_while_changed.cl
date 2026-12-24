// CL4004
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn main() { let mut s = String::from("a=b"); let mut v: Vec<&str> = Vec::new(); v.push(&s[1..]); s.push('x'); println!("{:?}", v); }
