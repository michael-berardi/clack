// CL4004
fn eat(s: String) {} struct H<'a> { t: &'a str } enum K<'a> { A(&'a str), B }  struct O { s: String } impl O { fn t(&self) -> &str { self.s.trim() } fn grow(&mut self) { self.s.push('x'); } } fn main() { let mut o = O { s: String::from(" a ") }; let t = o.t(); o.grow(); println!("{}", t); }
