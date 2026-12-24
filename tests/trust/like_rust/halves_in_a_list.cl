fn main() { let mut a = vec![0; 4]; let (x, y) = a.split_at_mut(2); let mut out = vec![x, y]; out[1][0] = 3; println!("{:?}", a); }
