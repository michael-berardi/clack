// CL4005
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  fn pick<'a>(a: &'a str, b: &'a str) -> &'a str { if a.len() > 1 { a } else { b } } fn main() { let a = String::from("abc"); let r; { let b = String::from("d"); r = pick(&a, &b); } println!("{}", r); }
