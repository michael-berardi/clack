struct P { name: String }
fn main() {
    let mut v = vec![P { name: "a".into() }, P { name: "bb".into() }];
    let mut own = Vec::new(); for p in &v { let n = &p.name; own.push(n.clone()); }
    let opt: Option<&P> = v.last(); let o2 = opt.map(|p| p.name.clone());
    let t: Option<String> = match v.first() { Some(p) => { let n = &p.name; Some(n.clone()) } None => None };
    v.clear(); v.push(P { name: "zz".into() }); println!("{:?} {:?} {:?}", own, o2, t);
    let s = String::from("one two"); let w = s.split(' ').next(); let c = w.clone(); let d = w.unwrap().clone(); println!("{:?} {}", c, d);
}
