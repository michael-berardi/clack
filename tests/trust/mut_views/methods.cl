fn main() { let mut v = vec![5, 3, 9, 1, 7, 2]; v[1..5].sort(); println!("{:?}", v); v[..3].reverse(); println!("{:?}", v); v[2..].fill(0); println!("{:?}", v);
 v[1..4].copy_from_slice(&[7, 8, 9]); v[1..4].swap(0, 2); println!("{:?}", v); v[1..].rotate_left(2); println!("{:?}", v); v[..4].sort_by(|a, b| b.cmp(a)); println!("{:?}", v); v[1..].sort_by_key(|x| *x % 4); println!("{:?}", v);
 v[1..4][0] = 77; v[2..][1] += 5; println!("{:?}", v); }
