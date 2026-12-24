fn main() { let all = vec![1, 2, 3, 4]; let mut left: &[i32] = &all; let mut n = 0; while let [f, r @ ..] = left { n += f; left = r; } println!("{}", n);
 let mut l = &all[..]; while let Some((f, r)) = l.split_first() { n += f; l = r; } println!("{}", n); }
