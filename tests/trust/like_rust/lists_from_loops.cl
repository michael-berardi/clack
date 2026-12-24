fn main() {
    let mut c = Vec::new(); for w in 0..2 { c.push("b".to_string()); } let mut p = Vec::new(); p.push(Some(c[0].len())); println!("{:?}", p);
    let mut up = Vec::with_capacity(4); for w in &c { up.push(w.to_uppercase()); } println!("{:?}", up);
    let mut best = None; for (i, w) in up.iter().enumerate() { if i > 0 { best = Some((i, w.clone())); } } println!("{:?}", best);
    let mut nest = Vec::new(); for i in 0..2 { let mut row = Vec::new(); for w in &up { row.push(w.len() + i); } nest.push(row); } println!("{:?}", nest);
}
