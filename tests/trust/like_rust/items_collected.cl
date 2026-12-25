fn main() { let mut a = vec![0; 3]; let out: Vec<&mut i32> = a.iter_mut().collect(); for c in out { *c += 1; } println!("{:?}", a); }
