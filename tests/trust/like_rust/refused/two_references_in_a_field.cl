// CL4005
struct H<'a> { l: Vec<&'a &'a str> }
impl<'a> H<'a> { fn add(&mut self, s: &'a &'a str) { self.l.push(s); } }
fn main() { let t = vec!["a"]; let mut h = H { l: vec![] }; { let w = t[0]; h.add(&w); } println!("{}", h.l[0]); }
