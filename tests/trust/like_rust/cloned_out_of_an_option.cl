struct P { name: String }
fn name<'a>(v: &'a [P], alt: &str) -> Option<&'a String> { for x in v { if x.name != alt { return Some(&x.name); } } None }
fn one<'a>(v: &'a P) -> &'a String { &v.name }
fn main() {
    let mut v = vec![P { name: "a".into() }, P { name: "bb".into() }];
    let own = name(&v, "a").cloned(); let two = one(&v[1]).clone(); let three = name(&v, "a").unwrap().clone(); let four = name(&v, "a").map(|s| s.clone()); let five: String = name(&v, "a").unwrap().to_owned();
    v.clear(); v.push(P { name: "zz".into() }); println!("{:?} {} {} {:?} {}", own, two, three, four, five);
}
