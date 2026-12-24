const K: i64 = 5;
fn add(x: &mut i64) -> i64 { *x += 1; *x }
fn main() { for _ in 0..3 { let r = &mut 5; *r += 1; let q = &mut K; *q += 1; println!("{} {} {} {}", r, q, add(&mut 7), add(&mut K)); } println!("{}", K); }
