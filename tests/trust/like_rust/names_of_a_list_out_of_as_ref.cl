struct P { name: String, kids: Vec<P> }
fn main() { let s = Some(vec![P { name: "a".to_string(), kids: vec![] }, P { name: "b".to_string(), kids: vec![P { name: "c".to_string(), kids: vec![] }] }]);
 let l = s.as_ref().unwrap(); let mut best = &l[0]; for x in l { if x.name > best.name { best = x; } for k in &x.kids { if k.name > best.name { best = k; } } } println!("{}", best.name);
 let e = s.as_ref().expect("x"); let mut n = &e[0].name; for x in e { n = &x.name; } println!("{}", n);
 let m = s.as_ref(); if let Some(v) = m { let mut z = &v[0]; for x in v { z = x; } println!("{}", z.name); }
}
