struct D(i64); impl Drop for D { fn drop(&mut self) { println!("d{}", self.0); } } struct B { items: Vec<D>, names: Vec<String>, one: D }
fn both(b: &B) -> (&Vec<D>, &Vec<String>) { let B { items, names, .. } = b; (items, names) }
fn some(b: &B) -> Option<(&Vec<D>, usize)> { match b { B { items, .. } if items.len() > 0 => Some((items, 3)), _ => None } }
fn main() { let mut b = B { items: vec![D(1)], names: vec!["a".into()], one: D(7) };
  { let B { items, names, one } = &b; let t = (items, names, one); println!("{} {} {}", t.0[0].0, t.1[0], t.2.0); let v = vec![(names, 1), (names, 2)]; println!("{}", v[1].0[0]); let s = Some(items); println!("{}", s.unwrap().len()); let a = [items, items]; println!("{}", a[1][0].0); }
  let (i, n) = both(&b); println!("{} {}", i.len(), n.len()); println!("{}", some(&b).map(|(v, k)| v.len() + k).unwrap()); b.items.push(D(2)); let own = { let B { names, .. } = &b; (names.clone(), names.len()) }; b.names.clear(); println!("{:?} {}", own, b.items.len()); }
