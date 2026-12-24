// CL3003
fn two<F: FnMut() + Clone>(f: F) { let mut g = f.clone(); g(); }
fn main() { let mut n = 0; two(|| n += 1); println!("{}", n); }
