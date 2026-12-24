// CL4004
struct P { a: i64, s: String }
fn f() { let mut v: Vec<Vec<P>> = vec![vec![P { a: 1, s: String::new() }]]; let mut kept: Vec<&P> = Vec::new(); for w in &v { for s in w { kept.push(s); } } v.clear(); println!("{} {}", kept[0].a, kept[0].s); }
fn main() {}
