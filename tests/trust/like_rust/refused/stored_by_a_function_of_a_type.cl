// CL4005
struct H<'a> { v: Vec<&'a String> }
impl<'a> H<'a> { fn put(h: &mut H<'a>, s: &'a String) { h.v.push(s); } fn first(h: &H<'a>) -> &'a String { h.v[0] } fn n(h: &H<'a>) -> usize { h.v.len() } }
fn main() { let mut h = H { v: vec![] }; { let s = String::from("gone"); H::put(&mut h, &s); } println!("{} {}", H::n(&h), H::first(&h)); }
