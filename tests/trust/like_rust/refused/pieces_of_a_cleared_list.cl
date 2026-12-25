// CL4004
fn main() { let mut v = vec![0; 4]; let ps: Vec<&mut [i32]> = v.chunks_mut(2).collect(); v.clear(); v.shrink_to_fit(); for p in ps { p[0] = 1; } }
