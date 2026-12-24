struct P { name: String, n: i64 }
fn best(v: &[P], f: impl Fn(&P) -> bool) -> Option<&P> { for x in v { if f(x) { return Some(x); } } None }
fn name<'a>(v: &'a [P], alt: &str) -> Option<&'a String> { for x in v { if x.name != alt { return Some(&x.name); } } None }
fn main() {
    let mut v = vec![P { name: "a".into(), n: 1 }, P { name: "bb".into(), n: 5 }];
    let r = best(&v, |p| p.n > 1).map(|p| p.n); v.push(P { name: "c".into(), n: 9 }); println!("{:?}", r);
    let r = { let alt = String::from("a"); name(&v, &alt) }; println!("{:?}", r);
    let own = name(&v, "a").cloned(); v.clear(); println!("{:?}", own);
    let nums = vec![4, 7, 2]; let mut top = None; for &n in &nums { if top.map_or(true, |t| n > t) { top = Some(n); } } drop(nums); println!("{:?}", top);
    let mut words = vec!["x".to_string(), "yy".to_string()]; let mut long: Option<&String> = None;
    for w in &words { if long.map_or(true, |l| w.len() > l.len()) { long = Some(w); } } let l = long.unwrap().clone(); words.clear(); println!("{l} {}", words.len());
    let mut words = vec!["x".to_string(), "yy".to_string()]; let mut lens = Vec::new(); for w in &words { lens.push(w.len()); } words.push("z".into()); println!("{:?} {}", lens, words.len());
    let mut copies = Vec::new(); for w in &words { copies.push(w.clone()); } words.clear(); println!("{:?}", copies);
    let mut pairs: Vec<(usize, String)> = Vec::new(); for (i, w) in copies.iter().enumerate() { pairs.push((i, w.to_uppercase())); } copies.clear(); println!("{:?}", pairs);
    let mut last = None; for n in [1, 2, 3] { last = Some(n); } println!("{:?}", last);
    let mut cur: Option<String> = None; let mut src = vec!["k".to_string()]; for s in &src { cur = Some(s.to_string()); } src.clear(); println!("{:?}", cur);
}
