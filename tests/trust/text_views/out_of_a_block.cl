struct P { a: i64, s: String }
fn main() { let p = P { a: 1, s: String::from("x") }; let q = P { a: 2, s: String::from("y") }; let g = if p.a > 5 { Some(&q.s) } else { let n = match &p { P { s, .. } => s }; Some(n) }; println!("{:?}", g); }
