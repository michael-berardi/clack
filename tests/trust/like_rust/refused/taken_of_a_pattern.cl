// CL3008
fn main() { let o = Some(vec![1]); if let Some(v) = o { let w = std::mem::take(&mut v); println!("{}", w.len()); } }
