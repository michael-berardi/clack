fn main() { let r; { let v = vec!["a", "b"]; r = *v.first().unwrap(); } println!("{}", r); let q; { let v = vec!["a", "b"]; q = Some(&v.get(1).unwrap()).copied().copied().unwrap(); } println!("{}", q);
 let o = vec!["x".to_string()]; let z = Some(&o.get(0).unwrap()).cloned().unwrap(); let w = Some(&o[0].as_str()).copied().unwrap(); println!("{} {}", z, w); }
