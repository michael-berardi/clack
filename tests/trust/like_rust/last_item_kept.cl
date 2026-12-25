fn main() { let mut a = vec![0; 3]; let mut last = None; for c in a.iter_mut() { if *c == 0 { last = Some(c); } } if let Some(c) = last { *c = 9; } println!("{:?}", a); }
