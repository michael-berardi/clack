// CL4004
fn main() { let mut a = vec![0; 3]; let mut out: Vec<&mut i32> = Vec::new(); for c in a.iter_mut() { out.push(&mut *c); out.push(&mut *c); } *out[1] = 4; }
