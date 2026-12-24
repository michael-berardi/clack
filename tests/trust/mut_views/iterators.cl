fn main() { let mut v = vec![1, 2, 3, 4, 5]; for (i, x) in v[1..].iter_mut().rev().enumerate() { *x *= i as i32; } println!("{:?}", v); let w = [10, 20, 30]; for (x, y) in v[1..4].iter_mut().zip(w.iter()) { *x += y; } println!("{:?}", v);
 v[2..].iter_mut().for_each(|x| *x -= 1); let s = &mut v[..2]; s[0] = 6; let t = &mut s[1..]; t[0] = 7; println!("{:?}", v); }
