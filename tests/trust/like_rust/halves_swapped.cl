fn main() { let mut v = vec![vec![1], vec![2]]; let (a, b) = v.split_at_mut(1); a[0].append(&mut b[0]); std::mem::swap(&mut a[0], &mut b[0]); println!("{:?}", v); }
