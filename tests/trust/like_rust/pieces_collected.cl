fn main() { let mut a = vec![0; 4]; let out: Vec<&mut [i32]> = a.chunks_mut(2).collect(); for c in out { c[0] += 1; } println!("{:?}", a); }
