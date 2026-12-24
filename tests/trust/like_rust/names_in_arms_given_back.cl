fn main() { let o = vec![format!("a{}", 1), format!("bc{}", 2)]; let d = "d".to_string(); let c = o.len() > 1;
 let r = if !c { &d } else { let t = o.iter().max_by_key(|x| x.len()).unwrap(); t }; println!("{}", r);
 let s = match c { true => { let t = &o[0]; t } false => &d }; println!("{}", s);
 let u = if c { let t = o.iter().min().unwrap(); let k = &t; *k } else { &d }; println!("{}", u);
 let v = if c { let t = { let k = o.last().unwrap(); k }; t } else { let q = &d; q }; println!("{} {}", v, o.len()); }
