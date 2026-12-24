// `&n` of an `n` that is a reference already, kept by what is outside the block it is written in.
fn main() {
    let v = vec![3, 4, 5]; let z = 0; let k = &z;
    for n in &v { let mut a: &&i32 = &k; if *n > 3 { a = &n; } println!("{}", **a); }
    for n in &v { let mut l = Vec::new(); for _ in 0..2 { l.push(&n); } let o = match n { 4 => Some(&n), _ => None }; println!("{} {:?}", **l[1], o); }
    if let Some(m) = v.iter().max() { let mut best = &k; loop { let c = &m; best = c; break; } println!("{}", best); }
}
