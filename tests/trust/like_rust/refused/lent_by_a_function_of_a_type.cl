// CL4004
struct H { v: Vec<String> }
impl H { fn first(h: &H) -> &String { &h.v[0] } fn n(h: &H) -> usize { h.v.len() } }
fn main() { let mut h = H { v: vec![String::from("a")] }; let f = H::first(&h); h.v.clear(); println!("{} {}", f, H::n(&h)); }
