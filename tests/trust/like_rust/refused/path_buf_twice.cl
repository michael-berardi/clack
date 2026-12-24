// CL4003
use std::path::PathBuf;
fn main() { let p = PathBuf::from("a"); let q = p; println!("{:?} {:?}", p, q); }
