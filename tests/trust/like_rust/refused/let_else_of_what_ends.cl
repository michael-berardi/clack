// CL4005
#[derive(Debug, Clone)] struct Item { s: String } enum B { Todo { items: Vec<Item>, at: u32 }, T(String) }
fn b() -> Vec<B> { vec![B::Todo { items: vec![Item { s: "u".into() }], at: 1 }, B::T("x".into())] }
fn main() { let b = b(); let mut t: Vec<&B> = b.iter().collect(); let n; { let own = B::Todo { items: vec![], at: 2 }; t[0] = &own; let B::Todo { items, .. } = t[0] else { panic!() }; n = items; } println!("{}", n.len()); }
