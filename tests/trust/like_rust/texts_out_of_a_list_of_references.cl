fn last<'a>(o: &'a Vec<String>, d: &'a String) -> &'a String { let l = vec![d, &o[0]]; let mut t = d; for x in &l { t = *x; } t }
fn last2<'a>(o: &'a Vec<String>, d: &'a String) -> &'a String { let l = vec![d, &o[0]]; let mut t = d; for x in l.iter() { if x.len() > 1 { t = x; } } t }
fn last3<'a>(o: &'a Vec<String>, d: &'a String) -> &'a String { let l = vec![d, &o[0]]; let mut t = d; for x in &l { t = x; } t }
fn main() { let o = vec![format!("ab{}", 1)]; let d = "d".to_string(); println!("{} {} {}", last(&o, &d), last2(&o, &d), last3(&o, &d)); }
