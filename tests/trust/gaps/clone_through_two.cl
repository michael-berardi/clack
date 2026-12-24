#[derive(Debug, Clone, PartialEq)] struct V { a: i64, s: String }
fn some(v: &[V]) -> Vec<&V> { v.iter().filter(|x| x.a > 1).collect() }
fn main() {
    let all = vec![V { a: 1, s: "x".into() }, V { a: 2, s: "y".into() }];
    let m = some(&all);
    let one = if let Some(p) = m.first() { if p.a != 2 { return; } (*p).clone() } else { V { a: 0, s: String::new() } };
    println!("{:?}", one);
}
