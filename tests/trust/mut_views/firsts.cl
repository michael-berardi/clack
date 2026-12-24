fn main() { let mut v = vec![1, 2, 3, 4, 5]; if let Some(x) = v.first_mut() { *x = 10; } if let Some(x) = v.last_mut() { *x = 50; } println!("{:?}", v);
 if let Some((h, t)) = v.split_first_mut() { *h += 1; t[0] = 20; } if let Some((l, r)) = v.split_last_mut() { *l += 1; r[0] = 0; } println!("{:?}", v);
 if let Some(p) = v.get_mut(1..3) { p[1] = 30; } println!("{:?}", v); println!("{}", v.get_mut(4..9).is_none()); if let Some(x) = v[2..].first_mut() { *x = 31; } let s = v.as_mut_slice(); s[3] = 40; println!("{:?}", v); }
