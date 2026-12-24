// CL3013
fn main() { for i in 0..3 { Some(1).map(|x| { if x > 0 { break; } x }); } }
