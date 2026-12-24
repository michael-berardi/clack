struct D(i64); impl Drop for D { fn drop(&mut self) { println!("d{}", self.0); } } enum B { Todo { items: Vec<D>, at: u32 }, T(String) }
fn main() { let b = vec![B::Todo { items: vec![D(1)], at: 1 }]; let B::Todo { items, at } = &b[0] else { panic!() }; println!("{} {at}", items[0].0); let B::Todo { items, at } = b.first().unwrap() else { panic!() }; println!("{} {at}", items[0].0); }
