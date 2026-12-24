struct D(i64); struct B { items: Vec<D>, at: u32 }
fn main() { let b = vec![B { items: vec![D(1)], at: 1 }]; let r = &b[0]; let (x, y) = match r { B { items, at } => (items, at) }; println!("{} {} {y}", std::ptr::eq(x, &b[0].items), x[0].0); let (p, q) = (&b[0].items, 4); println!("{} {q}", std::ptr::eq(p, x)); }
