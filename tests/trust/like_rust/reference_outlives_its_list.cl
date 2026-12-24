struct P { s: String }
fn main() { let d = P { s: "d".to_string() }; let mut l = vec![&d]; let mut t = &d; for x in &l { t = *x; } l.clear(); println!("{}", t.s); let mut u = &d; for (i, x) in l.iter().enumerate() { if i > 0 { u = *x; } } println!("{}", u.s); }
