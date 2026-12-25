// CL4005
#[derive(Debug, Clone)] struct Item { s: String } enum B { Todo { items: Vec<Item>, at: u32 }, T(String) }
fn b() -> Vec<B> { vec![B::Todo { items: vec![Item { s: "u".into() }], at: 1 }, B::T("x".into())] }
fn f() -> usize { 0 } fn g<'a>(k: &'a [B]) -> &'a Vec<Item> { let own = b(); let t: Vec<&B> = own.iter().collect(); let B::Todo { items, .. } = t[0] else { panic!() }; items } fn main() { println!("{}", g(&[]).len() + f()); }
