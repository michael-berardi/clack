// CL3008
struct H { v: Vec<i64> }
fn bad(h: &Vec<&mut H>) { let x = h[0]; x.v.push(1); }
fn main() { let mut a = H { v: vec![] }; bad(&vec![&mut a]); let t = std::task::spawn(async move { 1 }); let _ = t; }
