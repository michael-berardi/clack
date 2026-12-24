// CL3008
fn main() { let mut n = 1; let f = || { n += 1; n }; let v: Vec<i32> = (0..2).map(|_| f()).collect(); println!("{:?}", v); }
