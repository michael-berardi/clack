// CL3008
fn main() { let v = vec![1]; let w = std::mem::take(&mut v); println!("{}", w.len()); }
