const PRIMARY: &str = "primary"; const SECOND: &str = "b"; const IDS: [&str; 2] = [PRIMARY, SECOND];
mod other { pub fn label(id: &str, extras: usize) -> String { match id { super::PRIMARY => "Claude 1".into(), super::SECOND => "Claude 2".into(), _ => format!("Claude {}", extras + 3) } } }
fn load(extra: &[(&str, Option<&str>)]) -> Vec<(String, String)> {
    struct Slot { id: String, label: Option<String>, dir: Option<u8> }
    let mut slots: Vec<Slot> = IDS.iter().map(|id| Slot { id: (*id).to_string(), label: None, dir: Some(1) }).collect();
    for (id, l) in extra { let label = l.map(str::to_string); if let Some(s) = slots.iter_mut().find(|s| s.id == *id) { s.label = label; } else { slots.push(Slot { id: id.to_string(), label, dir: Some(2) }); } }
    let mut extras = 0;
    let named: Vec<(String, Option<String>, Option<u8>, String)> = slots.into_iter().map(|slot| { let fallback = other::label(&slot.id, extras); extras += usize::from(!matches!(slot.id.as_str(), PRIMARY | SECOND)); (slot.id, slot.label, slot.dir, fallback) }).collect();
    println!("{extras}"); named.into_iter().map(|(id, l, _, f)| (id, l.unwrap_or(f))).collect()
}
fn main() { println!("{:?}", load(&[])); println!("{:?}", load(&[("primary", Some("Mine")), ("kl", None), ("b", None), ("x", None)])); let v = load(&[("k", Some("K"))]); let n: Vec<_> = v.iter().map(|a| (a.0.as_str(), a.1.as_str())).collect(); assert_eq!(n, [("primary", "Claude 1"), ("b", "Claude 2"), ("k", "K")]); }
