// CL4005
fn keep<'a>(l: &mut Vec<&'a &'a i64>, x: &'a &'a i64) { l.push(x); }
fn main() { let v = vec![1i64]; let mut l: Vec<&&i64> = vec![]; if let Some(n) = v.get(0) { keep(&mut l, &n); } println!("{}", l[0]); }
