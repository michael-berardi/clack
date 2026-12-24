#[derive(Debug, Clone)] struct Item { s: String } enum B { Todo { items: Vec<Item>, at: u32 }, T(String) }
fn b() -> Vec<B> { vec![B::Todo { items: vec![Item { s: "u".into() }], at: 1 }, B::T("x".into())] }
fn main() { let b = b(); let mut t: Vec<&B> = b.iter().collect(); let B::Todo { items, .. } = t[0] else { panic!() }; t.clear(); t.push(&b[1]); println!("{} {}", items[0].s, t.len()); }
