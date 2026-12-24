struct P { s: String }
fn last<'a>(o: &'a Vec<P>, d: &'a P) -> &'a P { let l = vec![d, &o[0]]; let mut t = d; for x in &l { t = *x; } t }
fn n<'a>(o: &'a Vec<i64>, d: &'a i64) -> &'a i64 { let l = vec![d, &o[0]]; let mut t = d; for x in &l { t = *x; } t }
fn main() { let o = vec![P { s: format!("ab{}", 1) }]; let d = P { s: "d".to_string() }; println!("{} {}", last(&o, &d).s, n(&vec![4], &3)); }
