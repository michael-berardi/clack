// CL4004
#[derive(Debug, Clone)] struct Item { s: String } enum B { Todo { items: Vec<Item>, at: u32 }, T(String) }
fn b() -> Vec<B> { vec![B::Todo { items: vec![Item { s: "u".into() }], at: 1 }, B::T("x".into())] }
fn main() { let mut b = b(); let t: Vec<&B> = b.iter().collect(); let B::Todo { items, .. } = t[0] else { panic!() }; b.push(B::T("y".into())); println!("{}", items[0].s); }
