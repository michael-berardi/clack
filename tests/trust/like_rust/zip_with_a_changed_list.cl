fn main() {
    let l = vec![1, 2]; let mut n = vec![1, 2]; { let m = &mut n; for (s, x) in l.iter().zip(m.iter_mut()) { *x = s * 7; } } println!("{:?}", n);
    for (s, x) in l.iter().zip(&mut n) { *x += s; } println!("{:?}", n);
    l.iter().zip(n[1..].iter_mut()).for_each(|(s, x)| *x = *s); println!("{:?}", n);
    let mut names = vec!["a".to_string(), "b".to_string()]; for ((i, s), t) in l.iter().enumerate().zip(names.iter_mut()) { t.push_str(&format!("{}{}", i, s)); } println!("{:?}", names);
    let mut v = vec![1, 2, 3, 4]; { let (a, b) = v.split_at_mut(2); a.swap_with_slice(b); } println!("{:?}", v); for (i, c) in v.rchunks_mut(3).enumerate() { c[0] = i as i32; } println!("{:?}", v);
}
