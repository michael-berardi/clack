use std::collections::HashMap;
#[derive(Debug, Clone)] struct Item { s: String }
#[derive(Debug, Clone)] enum B { Todo { items: Vec<Item>, at: u32 }, T(String), Pair(i64, char) }
fn b() -> Vec<B> { vec![B::Todo { items: vec![Item { s: "u".into() }], at: 1 }, B::T("x".into()), B::Pair(4, 'c')] }
fn pick(b: &[B], i: usize) -> &B { &b[i] }
fn text(b: &[B]) -> &str { let B::T(t) = pick(b, 1) else { return "none" }; t }
fn items<'a>(m: &'a HashMap<String, B>, k: &str) -> Option<&'a Vec<Item>> { let B::Todo { items, .. } = m.get(k)? else { return None }; Some(items) }
fn main() {
    let b = b();
    let B::Todo { items: one, .. } = b.first().unwrap() else { panic!() };
    let B::Todo { items: two, at } = b.iter().next().unwrap() else { panic!() };
    let B::Todo { items: three, .. } = b.iter().find(|x| matches!(x, B::Todo { .. })).unwrap() else { panic!() };
    let B::Pair(n, c) = pick(&b, 2) else { panic!() };
    let B::T(t) = b.get(1).unwrap() else { panic!() };
    println!("{} {} {at} {} {n} {c} {t} {}", one[0].s, two.len(), three[0].s, text(&b));
    println!("{}", std::ptr::eq(one, two) && std::ptr::eq(two, three));
    for x in &b { let B::Pair(n, _) = x else { continue }; println!("{}", n + 1); }
    let m = HashMap::from([("a".to_string(), b[0].clone()), ("b".to_string(), b[1].clone())]);
    println!("{:?} {:?} {:?}", items(&m, "a"), items(&m, "b"), items(&m, "c"));
}
