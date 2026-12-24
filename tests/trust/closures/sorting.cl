use std::cmp::Ordering;
#[derive(Clone, Debug)]
struct P { name: String, age: i64, score: f64 }
fn by_age(a: &P, b: &P) -> Ordering { a.age.cmp(&b.age) }
fn main() {
    let mut v = vec![P{name:"bo".to_string(),age:3,score:1.5}, P{name:"al".to_string(),age:3,score:0.5}, P{name:"cy".to_string(),age:1,score:9.0}];
    v.sort_by(|a, b| a.age.cmp(&b.age).then_with(|| b.name.cmp(&a.name)));
    for p in &v { println!("{} {}", p.name, p.age); }
    v.sort_by_key(|p| p.name.clone());
    for p in v.iter() { println!("{}", p.name); }
    v.sort_by(|a, b| b.score.partial_cmp(&a.score).unwrap_or(Ordering::Equal));
    println!("{:?}", v.iter().map(|p| p.score).collect::<Vec<f64>>());
    v.sort_by_key(|p| (std::cmp::Reverse(p.age), p.name.clone()));
    println!("{:?}", v.iter().map(|p| p.name.as_str()).collect::<Vec<_>>());
    v.sort_by(by_age);
    println!("{:?}", v.iter().map(|p| p.age).collect::<Vec<_>>());
    v.retain(|p| p.age > 1);
    println!("{}", v.len());
    let mut n = vec![1, 1, 2, 3, 3, 3, 1];
    n.dedup_by_key(|x| *x);
    println!("{:?}", n);
    match 3.cmp(&4) { Ordering::Less => println!("less"), Ordering::Equal => println!("eq"), Ordering::Greater => println!("gt") }
    let mut big = Vec::new();
    for i in 0..1000 { big.push((i * 7919) % 1009); }
    big.sort_by(|a, b| b.cmp(a));
    let mut ok = true;
    for i in 1..big.len() { if big[i - 1] < big[i] { ok = false; } }
    println!("{} {}", ok, big[0]);
}
