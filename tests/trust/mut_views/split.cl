fn main() { let mut v = vec!["a".to_string(), "b".into(), "c".into(), "d".into()]; { let (l, r) = v.split_at_mut(2); l[0].push_str(&r[1]); r[0] = l[1].clone(); std::mem::swap(&mut l[1], &mut r[1]); } println!("{:?}", v);
 for c in v.chunks_mut(3) { c[0].push('!'); } for (i, c) in v.chunks_exact_mut(2).enumerate() { c[1].push_str(&i.to_string()); } println!("{:?}", v); }
