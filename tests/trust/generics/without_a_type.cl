trait Q {}
#[derive(Debug, Clone)] struct P { n: i64, s: String }
fn find<'a>(m: &'a Map<String, P>, k: &str) -> Option<&'a P> { m.get(k) }
fn main() {
  let mut v = vec![P { n: 1, s: "a".to_string() }, P { n: 2, s: "b".to_string() }];
  if let Some(p) = v.last() { println!("{}", p.s); } if let Some(p) = v.last_mut() { p.n = 9; } if let Some(p) = v.get_mut(0) { p.s.push('z'); }
  match v.get(1) { Some(p) => println!("{:?}", p), None => println!("none") } println!("{:?} {}", v.first().unwrap(), v.get(7).is_none());
  let nums = vec![4, 5]; let a = nums.get(0).unwrap(); println!("{}", *a + 1); let b = *nums.last().unwrap(); println!("{}", b);
  let mut m: Map<String, P> = Map::new(); m.insert("k".to_string(), P { n: 3, s: "m".to_string() });
  if let Some(p) = find(&m, "k") { println!("{}", p.n); } if let Some(p) = m.get_mut("k") { p.n += 1; } println!("{}", m.get("k").unwrap().n); println!("{}", m.get("x").is_some());
  let mut o = Some(P { n: 5, s: "o".to_string() }); if let Some(p) = o.as_mut() { p.n = 6; } println!("{}", o.as_ref().unwrap().n); if let Some(p) = &mut o { p.n += 1; } println!("{:?}", o);
}
