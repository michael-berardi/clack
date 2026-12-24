#[derive(Debug, Clone)] struct Item { state: String, label: String }
enum Block { Todo { items: Vec<Item>, at: u32 }, Text(String) }
fn main() {
    let blocks = vec![Block::Text("t".into()), Block::Todo { items: vec![Item { state: "unknown".into(), label: "Plan".into() }], at: 1 }];
    let todos: Vec<_> = blocks.iter().filter(|b| matches!(b, Block::Todo { .. })).collect();
    let Block::Todo { items, .. } = todos[0] else { panic!() };
    println!("{} {} {}", items.len(), items[0].state, items[0].label.starts_with("Pl"));
    let Block::Todo { items: again, at } = &blocks[1] else { panic!() }; println!("{} {at}", again.len());
    if let Block::Text(t) = &blocks[0] { println!("{t}"); }
}
