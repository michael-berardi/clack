fn main() { let all = vec![1, 2, 3, 4]; let mut v = vec![&all[..]]; { let p = &all[1..]; v.push(p); v.push(&all[2..]); } let mut o = None; if v.len() > 1 { let k = &all[..1]; o = Some(k); } println!("{:?} {:?}", v, o);
 let mut t = (&all[..], 1); { let k = &all[3..]; t.0 = k; } println!("{:?}", t); let mut m = std::collections::HashMap::new(); for i in 0..2 { m.insert(i, &all[i..i + 1]); } println!("{:?} {:?}", m[&0], m[&1]);
 let l: Vec<_> = (0..3).map(|i| &all[i..]).collect(); println!("{:?}", l); let z = if all.len() > 3 { &all[1..] } else { &all }; println!("{:?}", z); }
