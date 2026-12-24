// CL4004
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn two(s: &str) -> (&str, &str) { s.split_once('=').unwrap() } fn main() { let mut s = String::from("a=b"); let (k, v) = two(&s); s.push('x'); println!("{}{}", k, v); }
