struct D { id: String, enabled: bool, order: u32, name: String }
fn main() { let mut all = vec![D { id: "a".into(), enabled: true, order: 1, name: "n".into() }, D { id: "b".into(), enabled: true, order: 1, name: "m".into() }];
  for d in &mut all { match d.id.as_str() { "a" => (d.enabled, d.order) = (false, 5), "b" => (d.name, d.order) = ("Codex".into(), 2), _ => {} } }
  let one = all.iter_mut().find(|d| d.id == "a").unwrap(); (one.enabled, one.order, one.name) = (true, 9, "Main seat".into());
  for d in &all { println!("{} {} {} {}", d.id, d.enabled, d.order, d.name); } let mut p = [1, 2, 3]; (p[0], p[2]) = (p[2], p[0]); println!("{:?}", p); let (mut x, mut y) = (1, 2); (x, y) = (y, x + y); println!("{} {}", x, y); let r = &mut (0, 0); (r.0, _) = (4, 5); println!("{:?}", r); }
